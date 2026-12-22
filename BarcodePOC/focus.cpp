#include "../src/app/ipc.hpp"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <string_view>

// Record read-only status from the running simulator during the card test.
static bool argument(std::string_view input, unsigned& number) {
    auto result = std::from_chars(input.data(), input.data() + input.size(), number);
    return result.ec == std::errc{} && result.ptr == input.data() + input.size();
}

int main(int argc, char** argv) {
    unsigned pid{}, seconds{};
    if (argc != 3 || !argument(argv[1], pid) || !pid || !argument(argv[2], seconds) || seconds > 480) {
        std::fputs("Usage: FocusWatch SIMULATOR_PID SECONDS (0 = one sample, maximum 480)\n", stderr);
        return 2;
    }
    alignvr::Command request{};
    request.pid = pid;
    request.op = alignvr::Op::Status;
    const auto end = GetTickCount64() + seconds * 1000ULL;
    std::puts("pc_epoch_ms,pid,ipc_ok,xr_state,frame_age_ms,focused_with_fresh_frame,instance,session,entry");
    do {
        alignvr::Status s{};
        bool replied = alignvr::exchange(request, s);
        auto tick = GetTickCount64();
        using namespace std::chrono;
        auto pc = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        long long age = replied && s.lastFrame && tick >= s.lastFrame ? static_cast<long long>(tick - s.lastFrame) : -1;
        bool focused = replied && s.state == XR_SESSION_STATE_FOCUSED && age >= 0 && age <= 750;
        std::printf("%lld,%u,%d,%d,%lld,%d,%llu,%llu,%llu\n", pc, pid, replied, static_cast<int>(s.state),
                    age, focused, s.instance, s.session, s.entry);
        std::fflush(stdout);
        if (tick >= end) break;
        Sleep(250);
    } while (true);
}
