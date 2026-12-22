#include "app/ipc.hpp"
#include <iostream>
#include <iomanip>
#include <tuple>
#include <chrono>
#include <thread>
using namespace alignvr;

// One bounded diagnostic run, invoked by the investigator when the pilot is ready.
// Uses the existing authenticated status pipe. It never sends an alignment or trace command.
struct Recorder {
    std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, Result, uint64_t, uint64_t> previous{};
    bool record(const Status& s, std::ostream& output) {
        const auto key=std::make_tuple(s.instance,s.session,s.entry,s.ack,s.result,s.originSerial,s.localOriginSerial);
        if(key==previous) return false;
        previous=key;
        output << GetTickCount64() << ',' << s.instance << ',' << s.session << ',' << s.entry
               << ',' << s.ack << ',' << unsigned(s.result) << ',' << s.originSerial << ',' << s.localOriginSerial
               << ',' << s.sampleTime << ',' << s.sampleTick << ',' << s.scatter << ',' << s.signature
               << ',' << s.sample.position.x << ',' << s.sample.position.y << ',' << s.sample.position.z
               << ',' << s.sample.orientation.x << ',' << s.sample.orientation.y
               << ',' << s.sample.orientation.z << ',' << s.sample.orientation.w << '\n' << std::flush;
        return true;
    }
};
int main(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--check") {
        Recorder rec;
        Status s; s.instance=1; s.session=1; s.entry=1; s.ack=1; s.result=Result::Pending;
        bool ok=rec.record(s,std::cout) && !rec.record(s,std::cout);
        s.result=Result::Sampled; s.sample.position={1,2,3};
        ok=ok && rec.record(s,std::cout);
        ++s.ack; s.result=Result::Observed;
        return ok && rec.record(s,std::cout) ? 0 : 1;
    }
    if(argc!=2) return 2;
    char* end=nullptr;
    const auto pid=strtoul(argv[1],&end,10);
    if(!pid || !end || *end) return 2;
    Command statusOnly; statusOnly.pid=pid; statusOnly.op=Op::Status;
    Recorder recorder;
    std::cout << std::setprecision(10)
              << "tick,instance,session,entry,ack,result,stageChange,localChange,sampleXRTime,sampleTick,"
                 "sampleSpreadM,signature,x,y,z,qx,qy,qz,qw\n";
    const auto until=GetTickCount64()+60000;
    while(GetTickCount64()<until) {
        Status status;
        if(exchange(statusOnly,status)) {
            recorder.record(status,std::cout);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
    }
}