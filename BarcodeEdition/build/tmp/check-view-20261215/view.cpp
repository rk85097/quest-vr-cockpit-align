#include "app/ipc.hpp"
#include <SimConnect.h>
#include <cstring>
using namespace alignvr;
extern "C" __declspec(dllexport) int readStatus(DWORD pid, double *data) {
    Command q{}; q.pid = pid;
    Status s{};
    if (!exchange(q,s)) return 0;
    auto push=[&](double n){*data++=n;};
    push(s.instance);push(s.session);push(s.entry);push(s.originSerial);push(s.localOriginSerial);push(s.state);
    push(s.active);push(s.recovery);push(s.unsupported);push((int)s.result);push(s.signature);push(s.traceRunning);push(s.traceCount);
    push(s.lastFrame ? GetTickCount64()-s.lastFrame : 999999);push(s.ack);push(s.sampleTick);push(s.viewFlags);
    for(auto &p:{s.sample, s.sampleMapping}){
        push(p.position.x);push(p.position.y);push(p.position.z);
        push(p.orientation.x);push(p.orientation.y);push(p.orientation.z);push(p.orientation.w);
    }
    return 1;
}
