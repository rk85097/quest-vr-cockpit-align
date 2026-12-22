#include "../src/app/sim.hpp"
#include "../src/app/ipc.hpp"
#include "../src/app/space_input.hpp"
#include <iostream>
#include <thread>
#include <atomic>
using namespace alignvr;

static uint64_t ticks() {
    LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart;
}
static std::atomic<uint64_t> simSpace{};
static void physicalSpace() {simSpace=ticks();}

struct KeyWatch {
    std::atomic<uint64_t> last{};
    std::jthread worker;
    explicit KeyWatch(DWORD pid): worker([this,pid](std::stop_token stop) {
        bool held=bool(GetAsyncKeyState(VK_SPACE)&0x8000);
        while(!stop.stop_requested()) {
            bool down=bool(GetAsyncKeyState(VK_SPACE)&0x8000);
            DWORD foreground=0; GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
            if(down && !held && foreground==pid) last=ticks();
            held=down; Sleep(4);
        }
    }) {}
};

struct Trial {
    Simulator sim;
    Status s{};
    Command base{};
    uint64_t origin{},local{}, latest{};
    int camera{};
    std::string aircraft, title;

    bool status() {
        Command c{}; c.pid=base.pid;
        return exchange(c,s);
    }
    bool current() {
        sim.dispatch();
        return sim.eligible(camera) && sim.aircraftFile==aircraft && sim.camera.title==title && status() &&
               s.instance==base.instance && s.session==base.session && s.entry==base.entry &&
               s.originSerial==origin && s.localOriginSerial==local && s.state==XR_SESSION_STATE_FOCUSED &&
               !s.unsupported && s.spaces==3 && tracked(s.viewFlags) && s.lastFrame &&
               GetTickCount64()-s.lastFrame<250 && s.viewTick && GetTickCount64()-s.viewTick<500;
    }
    Result command(Op op, Pose p=identity) {
        if(!current()) throw std::runtime_error("Pilot view or tracking context changed");
        LARGE_INTEGER q;QueryPerformanceCounter(&q);
        Command c=base; c.op=op; c.id=latest=uint64_t(q.QuadPart); c.expires=GetTickCount64()+2000; c.pose=p;
        if(!exchange(c,s)||s.reply!=Result::Pending) throw std::runtime_error("Layer rejected trial command");
        return s.reply;
    }
    void wait(Result expected,unsigned ms) {
        const auto until=GetTickCount64()+ms;
        do {
            Sleep(12);
            if(!current()) throw std::runtime_error("Pilot view or tracking context changed");
            if(s.ack==latest && s.result==expected) return;
            if(s.ack==latest && s.result!=Result::Pending && s.result!=Result::Ready)
                throw std::runtime_error("Layer could not validate the operation");
        } while(GetTickCount64()<until);
        throw std::runtime_error("Layer timed out");
    }
    void bindContext() {
        base.instance=s.instance; base.session=s.session; base.entry=s.entry;
        origin=s.originSerial; local=s.localOriginSerial; camera=sim.camera.index; aircraft=sim.aircraftFile;
        title=sim.camera.title;
    }
    void openForSpace(DWORD pid, const Json& request) {
        base.pid=pid;
        auto name=wide(request.at("cancelEvent").get<std::string>());
        Handle stop(OpenEventW(SYNCHRONIZE,FALSE,name.c_str()));
        if(!stop.ok()) throw std::runtime_error("Restore stop signal unavailable");
        sim.open(nullptr);
        SpaceSettling settling{GetTickCount64()};
        // Recenter can interrupt frames or change the origin. Wait only for this press.
        do {
            sim.dispatch();
            bool live=false, originChanged=false;
            if(status() && s.entry) {
                if(base.entry && (s.instance!=base.instance || s.session!=base.session || s.entry!=base.entry))
                    throw std::runtime_error("The VR session changed.");
                originChanged=s.originSerial!=origin || s.localOriginSerial!=local ||
                              sim.camera.index!=camera || sim.aircraftFile!=aircraft || sim.camera.title!=title;
                bindContext();
                live=current();
            }
            if(settling.ready(GetTickCount64(),live,originChanged)) return;
            if(WaitForSingleObject(stop,100)!=WAIT_TIMEOUT) throw std::runtime_error("Restore stopped");
        } while(GetTickCount64()-settling.start<5000);
        if(!sim.eligible()) throw std::runtime_error("Unpause MSFS and select a cockpit pilot view.");
        throw std::runtime_error("VR tracking did not settle. Return to the cockpit in Virtual Desktop.");
    }
    void open(DWORD pid) {
        base.pid=pid;
        sim.open(nullptr);
        auto until=GetTickCount64()+5000;
        while(GetTickCount64()<until && !sim.eligible()) {sim.dispatch();Sleep(20);}
        if(!sim.eligible()||!status()) throw std::runtime_error("Enter VR in an unpaused cockpit pilot view.");
        bindContext();
        if(!current()) throw std::runtime_error("Live VR view is unavailable");
    }
    Json context() const {
        return {{"epoch",{base.instance,base.session,base.entry,origin,local}},{"camera",camera},
                {"aircraft",aircraft},{"title",title}};
    }
    Json readSeat(bool interactive) {
        const auto initialRemembered=s.rememberedId;
        const auto begun=GetTickCount64();
        LARGE_INTEGER hz; QueryPerformanceFrequency(&hz);
        KeyWatch keyboard(base.pid); sim.onSpace=physicalSpace;
        Command diag=base;
        auto diagnostics=[&](Op op) {
            diag.id=ticks();diag.op=op;diag.expires=GetTickCount64()+1600;
            return exchange(diag,s) && s.instance==base.instance && s.session==base.session && s.entry==base.entry;
        };
        uint64_t index=s.traceRunning?s.traceCount:0;
        if(!s.traceRunning && (!diagnostics(Op::Trace) || s.reply!=Result::Ready))
            throw std::runtime_error("Cannot start the manual-reset observation");
        unsigned serial=0, approve=0;
        uint64_t edge=0, seenKey=0, seenSim=0, usedReference=0, approvalTime=0;
        bool keySeen=false, simSeen=false, pending=false;
        std::optional<Json> captured;
        uint64_t recentIndex=index, recentTick=GetTickCount64();
        auto notify=[&](const char* state) {
            if(interactive) std::cout<<Json({{"state",state},{"serial",serial}}).dump()<<std::endl;
        };
        std::vector<Trace> heads,refs;
        Trace query{};
        auto report=[&](const Pose& pose,const char* source) {
            auto h=upright(pose); if(!h) throw std::runtime_error("Invalid seated heading");
            // Copy the sampled head before the status reply is replaced. Read the
            // unchanged layer mapping without clearing it or triggering a reset.
            command(Op::ApproveView);wait(Result::Sampled,1800);
            if(!valid(s.sampleMapping)) throw std::runtime_error("Cannot read live mapping");
            Json out=context();out["seat"]=poseJson(*h);out["basis"]=poseJson(compose(s.sampleMapping,*h));
            out["source"]=source;return out;
        };
        std::cout<<"LISTENING"<<std::endl;
        const auto until=begun+90000;
        do {
            Sleep(15);
            if(!current()) throw std::runtime_error("Seat reference context changed");
            if(!interactive && s.rememberedId && s.rememberedId!=initialRemembered &&
               s.ack==s.rememberedId && s.result==Result::Sampled && GetTickCount64()-s.sampleTick<600)
                return report(s.sample,"companion manual-reset sample");
            auto k=keyboard.last.load(), v=simSpace.load();
            bool newKey=k!=seenKey, newSim=v!=seenSim;
            if(newKey || newSim) {
                auto press=newKey?k:v;
                // Windows and SimConnect can report the same press on successive polls.
                bool echo=edge && std::abs(double(press)-double(edge))<.22*hz.QuadPart &&
                          !(newKey && keySeen) && !(newSim && simSeen);
                if(!echo) {
                    edge=press; ++serial; approve=0; captured.reset(); pending=true;
                    keySeen=simSeen=false; notify("pending");
                }
                keySeen|=newKey; simSeen|=newSim; seenKey=k; seenSim=v;
            }
            const auto count=s.traceCount;
            const bool running=s.traceRunning;
            // The bounded layer trace retains recent frames. Read them on a press only.
            while(pending && index<count) {
                diag.index=index;
                if(!diagnostics(Op::ReadTrace) || s.reply!=Result::None) break;
                ++index;
                const auto e=s.trace;
                if(e.event==Event::Raw && tracked(e.flags)) heads.push_back(e);
                if((e.event==Event::Views || e.event==Event::Locate) && tracked(e.flags)) query=e;
                if(e.event==Event::Reference && (e.detail==XR_REFERENCE_SPACE_TYPE_STAGE ||
                   e.detail==XR_REFERENCE_SPACE_TYPE_LOCAL) && query.qpc && e.qpc>=query.qpc &&
                   e.qpc-query.qpc<uint64_t(hz.QuadPart)/5) {
                    Trace ref=e; ref.time=query.time; refs.push_back(ref);
                }
            }
            if(pending) for(const auto& ref:refs) {
                if(heads.empty() || ref.qpc<=usedReference || double(ref.qpc)-double(edge)<-.045*hz.QuadPart ||
                   double(ref.qpc)-double(edge)>.65*hz.QuadPart) continue;
                const Trace* best=&heads.front();
                for(const auto& h:heads) if(std::abs(h.time-ref.time)<std::abs(best->time-ref.time))best=&h;
                if(std::abs(best->time-ref.time)<=20000000) {
                    captured=report(best->pose,"native XR reset with physical Space press");
                    if(!interactive) return *captured;
                    usedReference=ref.qpc; pending=false; notify("ready"); break;
                }
            }
            if(pending && ticks()-edge>uint64_t(hz.QuadPart)*2) {
                if(!interactive) throw std::runtime_error("Space was pressed without a matching MSFS reset");
                pending=false; notify("retry");
            }
            if(!pending) {heads.clear();refs.clear();query={};}
            if(!pending && GetTickCount64()-recentTick>=250) {
                index=std::max(index,recentIndex);
                recentIndex=count; recentTick=GetTickCount64();
            }
            if(!running && (!pending || index>=count)) {
                if(!diagnostics(Op::Trace)||s.reply!=Result::Ready) throw std::runtime_error("Lost reset observation");
                index=recentIndex=0; recentTick=GetTickCount64();
            }
            if(interactive) {
                DWORD bytes=0;
                if(!PeekNamedPipe(GetStdHandle(STD_INPUT_HANDLE),nullptr,0,nullptr,&bytes,nullptr))
                    throw std::runtime_error("Manual setup was closed");
                if(bytes) {
                    std::string line;
                    if(!std::getline(std::cin,line)) throw std::runtime_error("Manual setup was closed");
                    auto requested=std::stoul(line);
                    if(requested==serial && captured && !pending) {
                        approve=serial; approvalTime=GetTickCount64();
                    } else notify(pending?"pending":captured?"ready":"retry");
                }
                // Drain late input before accepting the exact revision the pilot saw.
                if(approve && approve==serial && captured && GetTickCount64()-approvalTime>=250 &&
                   keyboard.last.load()==seenKey && simSpace.load()==seenSim) {
                    (*captured)["approvedReset"]=approve;
                    return *captured;
                }
            }
        } while(interactive || GetTickCount64()<until);
        throw std::runtime_error("Neither Windows nor SimConnect reported a Space press in the focused cockpit");
    }
    static Pose planPose(const Json& j) {
        auto t=j.at("position").get<std::vector<float>>(),q=j.at("quaternion").get<std::vector<float>>();
        if(t.size()!=3||q.size()!=4) throw std::runtime_error("Malformed pose");
        Pose p{{q[0],q[1],q[2],q[3]},{t[0],t[1],t[2]}};
        if(!valid(p)||std::abs(dot(p.orientation,p.orientation)-1)>.002f)
            throw std::runtime_error("Invalid pose");
        return p;
    }
    void tune(const Json& plan) {
        auto now=context();
        for(auto key:{"epoch","camera","aircraft","title"}) if(plan.at(key)!=now.at(key))
            throw std::runtime_error("Room or pilot view changed. Begin a fresh setup.");
        auto start=planPose(plan.at("initial")),basis=planPose(plan.at("basis")),k=planPose(plan.at("target"));
        auto delta=plan.at("move").get<std::vector<float>>();
        if(delta.size()!=4 || !std::all_of(delta.begin(),delta.end(),[](float f){return std::isfinite(f);}))
            throw std::runtime_error("Invalid adjustment");
        auto next=nudge(start,k,{delta[0],delta[1],delta[2]},delta[3]);
        if(!next) throw std::runtime_error("Adjustment exceeds one metre or 45 degrees");
        auto desired=correction(basis,*next);
        command(Op::Apply,desired);wait(Result::Applied,2400);
        if(!s.active) throw std::runtime_error("Camera adjustment was not applied");
        std::cout<<Json({{"target",poseJson(*next)},{"mapping",poseJson(desired)}}).dump()<<std::endl;
    }
    void restore(const Json& plan) {
        auto name = wide(plan.value("cancelEvent",std::string{}));
        Handle stop(name.empty() ? nullptr : OpenEventW(SYNCHRONIZE,FALSE,name.c_str()));
        if (!name.empty() && !stop.ok()) throw std::runtime_error("Restore stop signal unavailable");
        auto stopped = [&] { return stop.ok() && WaitForSingleObject(stop,0)!=WAIT_TIMEOUT; };
        auto checkStop = [&] {
            if (stopped()) throw std::runtime_error("Restore stopped");
        };
        checkStop();
        const auto now=context();
        for(auto key:{"epoch","camera","aircraft","title"}) if(plan.at(key)!=now.at(key))
            throw std::runtime_error("Trial no longer matches the measured flight");
        auto target=plan.at("target").get<std::vector<float>>();
        if(target.size()!=4) throw std::runtime_error("Invalid target");
        Pose seat{yaw(target[3]),{target[0],target[1],target[2]}};
        if(!valid(seat)||length(seat.position)>10) throw std::runtime_error("Invalid measured target");
        if(plan.contains("forward")) {
            auto forward=planPose(plan.at("forward")); Pose last{}; unsigned stable=0;
            auto until=GetTickCount64()+22000;
            do {
                checkStop();
                command(Op::ApproveView);wait(Result::Sampled,1600);
                auto head=upright(s.sample);
                if(head && angle(head->orientation,forward.orientation)<rad(16)) {
                    if(stable && (length(difference(head->position,last.position))>.006f ||
                                  angle(head->orientation,last.orientation)>rad(.8f))) stable=0;
                    last=*head;
                    if(++stable>=5) break;
                } else stable=0;
                Sleep(140);
            } while(GetTickCount64()<until);
            if(stable<5) throw std::runtime_error("Face along the cockpit and hold still. Retry the restore.");
        }
        // Sample the native reset at the
        // frame where MSFS recreated its base space. Never reuse a prior reset.
        command(Op::ApproveView);wait(Result::Sampled,2000);
        const bool hadMap=s.active;
        const Pose previous=s.sampleMapping;
        bool resetSent=false;
        try {
            checkStop();
            command(Op::ArmBaseline);wait(Result::Ready,1800);
            checkStop();
            auto serial=sim.freshSerial;
            if(!sim.refresh()) throw std::runtime_error("Cannot refresh camera");
            const auto until=GetTickCount64()+800;
            do { sim.dispatch();Sleep(5); } while(GetTickCount64()<until &&
                (!sim.dialogKnown || sim.freshSerial==serial));
            if(sim.freshSerial==serial || !sim.eligible(camera)) throw std::runtime_error("Could not confirm the current pilot view.");
            command(Op::Trigger);wait(Result::Pending,600);
            checkStop();
            if(!sim.reset()) throw std::runtime_error("Simulator reset unavailable");
            resetSent=true;
            wait(Result::Observed,2600);
            if(!s.signature) throw std::runtime_error("Missing native reset signature");
            auto native=upright(s.sample);
            if(!native) throw std::runtime_error("Invalid native reset pose");
            auto map=correction(*native,seat);
            checkStop();
            command(Op::Apply,map);wait(Result::Applied,2400);
            if(!s.active) throw std::runtime_error("Mapping was not active after apply");
            std::cout<<Json({{"applied",true},{"mapping",poseJson(map)},{"reset",true}}).dump()<<std::endl;
        } catch(...) {
            // Abort only our pending command and only within the original epoch.
            if(current() && s.ack==latest) {
                if(s.result==Result::Ready || s.result==Result::Pending) {
                    try {command(Op::Abort);wait(Result::Cancelled,900);} catch(...) {}
                }
                if(!stopped() && !resetSent && hadMap && !s.active) {
                    try {command(Op::Apply,previous);wait(Result::Applied,1800);} catch(...) {}
                }
            }
            if(resetSent) std::cerr<<"MSFS received its native reset; QR restore was not verified.\n";
            throw;
        }
    }
};

int main(int argc,char** argv) {
    try {
        if(argc<3) return 2;
        Trial t;
        DWORD pid=DWORD(std::stoul(argv[2]));
        std::string mode=argv[1];
        if(mode=="space") {
            t.openForSpace(pid,Json::parse(std::cin));
            std::cout<<t.context().dump()<<std::endl;
            return 0;
        }
        t.open(pid);
        if(mode=="seat" || mode=="manual") {auto result=t.readSeat(mode=="manual");std::cout<<result.dump()<<std::endl;}
        else if(mode=="mapping") {
            t.command(Op::ApproveView);t.wait(Result::Sampled,1800);
            auto result=t.context();result["mapping"]=poseJson(t.s.sampleMapping);
            std::cout<<result.dump()<<std::endl;
        }
        else if(mode=="status") std::cout<<t.context().dump()<<std::endl;
        else if((mode=="tune" || mode=="restore") && argc==4) {
            const auto plan=std::string_view(argv[3])=="-" ? Json::parse(std::cin) : Json::parse(readFile(argv[3]));
            if(mode=="tune") t.tune(plan);
            else t.restore(plan);
        }
        else return 2;
    } catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
    return 0;
}
