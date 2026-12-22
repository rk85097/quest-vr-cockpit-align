#pragma once
#include <windows.h>
#include <sddl.h>
#include <string>
#include <vector>
#include <filesystem>
#include <stdexcept>
namespace alignvr {
namespace fs = std::filesystem;
struct Handle {
    HANDLE h{};
    explicit Handle(HANDLE v = nullptr) : h(v) {}
    ~Handle() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    operator HANDLE() const {
        return h;
    }
    bool ok() const {
        return h && h != INVALID_HANDLE_VALUE;
    }
};
inline std::wstring wide(std::string s) {
    if (s.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
inline std::string utf8(std::wstring s) {
    if (s.empty())
        return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string w(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n, nullptr, nullptr);
    return w;
}
inline std::wstring env(const wchar_t* key) {
    wchar_t v[32768]{};
    auto n = GetEnvironmentVariableW(key, v, 32768);
    return n && n < 32768 ? v : L"";
}
inline fs::path module() {
    wchar_t s[32768]{};
    GetModuleFileNameW(nullptr, s, 32768);
    return s;
}
inline fs::path dataDir() {
    return fs::path(env(L"LOCALAPPDATA")) / L"VRCockpitAlign";
}
inline fs::path installDir() {
    return fs::path(env(L"LOCALAPPDATA")) / L"Programs" / L"VRCockpitAlign" / L"1.0";
}
inline void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
struct UserSecurity {
    PSECURITY_DESCRIPTOR sd{};
    SECURITY_ATTRIBUTES sa{sizeof(sa)};
    UserSecurity() {
        HANDLE token{};
        check(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token), "Cannot identify current user");
        Handle close(token);
        DWORD n{};
        GetTokenInformation(token, TokenUser, nullptr, 0, &n);
        std::vector<BYTE> buf(n);
        check(GetTokenInformation(token, TokenUser, buf.data(), n, &n), "Cannot read user SID");
        LPWSTR sid{};
        check(ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &sid),
              "Invalid user SID");
        std::wstring acl = L"D:P(A;;GA;;;" + std::wstring(sid) + L")";
        LocalFree(sid);
        check(ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(), SDDL_REVISION_1, &sd, nullptr),
              "Cannot secure IPC");
        sa.lpSecurityDescriptor = sd;
    }
    ~UserSecurity() {
        LocalFree(sd);
    }
};
inline bool ioWait(HANDLE file, OVERLAPPED& ov, HANDLE stop, DWORD timeout, DWORD& transferred) {
    HANDLE events[] = {ov.hEvent, stop};
    if (WaitForMultipleObjects(stop ? 2 : 1, events, FALSE, timeout) != WAIT_OBJECT_0) {
        CancelIoEx(file, &ov);
        GetOverlappedResult(file, &ov, &transferred, TRUE);
        return false;
    }
    return GetOverlappedResult(file, &ov, &transferred, FALSE) != FALSE;
}
inline bool transfer(HANDLE pipe, HANDLE event, HANDLE stop, void* data, DWORD size, bool write,
                     DWORD timeout = 500) {
    OVERLAPPED ov{};
    ov.hEvent = event;
    ResetEvent(event);
    DWORD bytes{};
    BOOL ok = write ? WriteFile(pipe, data, size, &bytes, &ov) : ReadFile(pipe, data, size, &bytes, &ov);
    if (!ok && (GetLastError() != ERROR_IO_PENDING || !ioWait(pipe, ov, stop, timeout, bytes)))
        return false;
    return bytes == size;
}
} // namespace alignvr
