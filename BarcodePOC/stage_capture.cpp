#include "../src/app/ipc.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace alignvr;

// Use only the layer's bounded diagnostic recorder. The calibration commands and
// the live mapping are never involved in this capture.
static unsigned long long counter() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}
int main(int argc,char** argv) {
    if(argc!=2 && (argc!=3 || std::string(argv[2])!="--wall")) return 2;
    const bool brief=argc==3;
    auto name = env(L"COCKPIT_QR_STOP");
    Handle stop(name.empty() ? nullptr : OpenEventW(SYNCHRONIZE,FALSE,name.c_str()));
    if (!name.empty() && (!stop.ok() || WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)) return 8;
    Command c{};
    c.pid=static_cast<DWORD>(std::strtoul(argv[1],nullptr,10));
    Status s{};
    if(!exchange(c,s) || s.state!=XR_SESSION_STATE_FOCUSED || !s.lastFrame ||
       GetTickCount64()-s.lastFrame>250 || (s.traceRunning && !brief)) {
        std::fputs("Waiting for a focused VR session and available recorder\n",stderr);return 3;
    }
    c.instance=s.instance; c.session=s.session; c.entry=s.entry;
    auto command=[&](Op op) {
        c.op=op; c.id=counter(); c.expires=GetTickCount64()+1500;
        return exchange(c,s) && s.instance==c.instance && s.session==c.session && s.entry==c.entry;
    };
    bool joining=s.traceRunning;
    uint64_t index=joining?s.traceCount:0;
    if(!joining && (!command(Op::Trace) || s.reply!=Result::Ready)) return 4;
    LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
    auto q0=counter();
    auto wall=std::chrono::duration<double,std::milli>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::printf("META,%llu,%llu,%llu,%llu,%llu,%u,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",
        s.instance,s.session,s.entry,s.originSerial,s.localOriginSerial,s.originKnown,
        s.origin.position.x,s.origin.position.y,s.origin.position.z,s.origin.orientation.x,s.origin.orientation.y,
        s.origin.orientation.z,s.origin.orientation.w);
    // A full trace can fill its bounded buffer before ten seconds. Read in
    // batches while it is active, without asking for further render-thread work.
    auto deadline=GetTickCount64()+(brief?5600:11000);
    do {
        if (stop.ok()) {
            if (WaitForSingleObject(stop,150)!=WAIT_TIMEOUT) return 8;
        } else Sleep(150);
        c.op=Op::Status;
        if(!exchange(c,s) || s.instance!=c.instance || s.session!=c.session || s.entry!=c.entry) return 5;
        const auto count=s.traceCount;
        bool running=s.traceRunning;
        if(index>count || s.state!=XR_SESSION_STATE_FOCUSED) return 6;
        while(index<count) {
            if (stop.ok() && index%32==0 && WaitForSingleObject(stop,0)!=WAIT_TIMEOUT) return 8;
            c.index=index++;
            bool read=false;
            for(int tries=0;tries<3 && !read;++tries) {
                read=command(Op::ReadTrace) && s.reply==Result::None;
                if(!read) Sleep(8);
            }
            if(!read) return 7;
            const auto& e=s.trace;
            if(e.event!=Event::Raw && e.event!=Event::Origin && e.event!=Event::Locate &&
               e.event!=Event::Views && e.event!=Event::Submission) continue;
            auto& p=e.pose;
            double time=wall+(static_cast<double>(e.qpc)-q0)*1000./hz.QuadPart;
            const char* kind=e.event==Event::Raw?"HEAD":e.event==Event::Origin?"ORIGIN":
                e.event==Event::Locate?"LOCATE":e.event==Event::Views?"VIEWS":"SUBMIT";
            std::printf("%s,%.3f,%lld,%llu,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%llu,%llu\n",
                kind,time,e.time,e.flags,e.detail,p.position.x,p.position.y,p.position.z,
                p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w,e.a,e.b);
        }
        std::fflush(stdout);
        if(!running) {
            if(!brief || GetTickCount64()+450>=deadline) break;
            if(!command(Op::Trace) || s.reply!=Result::Ready) return 4;
            index=0;
        }
    } while(GetTickCount64()<deadline);
    return 0;
}
