#pragma once
#include "../core/protocol.hpp"
#include "../core/win.hpp"
namespace alignvr {
inline bool exchange(const Command& c, Status& reply) {
    auto name = pipeName(c.pid);
    auto connect = [&] {
        return CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    };
    HANDLE channel = connect();
    if (channel == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY && WaitNamedPipeW(name.c_str(), 150))
        channel = connect();
    Handle pipe(channel);
    if (!pipe.ok())
        return false;
    ULONG pid{};
    if (!GetNamedPipeServerProcessId(pipe, &pid) || pid != c.pid)
        return false;
    Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!transfer(pipe, event, nullptr, (void*)&c, sizeof(c), true, 200) ||
        !transfer(pipe, event, nullptr, &reply, sizeof(reply), false, 200))
        return false;
    BYTE ack = 1;
    transfer(pipe, event, nullptr, &ack, 1, true, 100);
    return reply.version == wireVersion && reply.bytes == sizeof(reply) && reply.pid == c.pid;
}
} // namespace alignvr
