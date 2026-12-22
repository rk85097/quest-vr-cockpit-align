#include "../src/core/win.hpp"
#include <psapi.h>
#include <iostream>
using namespace alignvr;
namespace {
struct Windows {
    DWORD pid{};
    HWND found{};
    std::wstring type;
};
BOOL CALLBACK match(HWND h, LPARAM arg) {
    auto& info = *(Windows*)arg;
    DWORD pid{};
    GetWindowThreadProcessId(h, &pid);
    wchar_t cls[256]{};
    GetClassNameW(h, cls, 256);
    if (pid == info.pid && info.type == cls) {
        info.found = h;
        return FALSE;
    }
    return TRUE;
}
HWND find(DWORD pid, const wchar_t* cls) {
    Windows info{pid, {}, cls};
    for (int i = 0; i < 80 && !info.found; i++) {
        EnumWindows(match, (LPARAM)&info);
        if (!info.found)
            Sleep(25);
    }
    return info.found;
}
void action(HWND w, int id) {
    DWORD_PTR ignored{};
    check(SendMessageTimeoutW(w, WM_COMMAND, id, 0, SMTO_ABORTIFHUNG, 1000, &ignored) != 0, "GUI did not respond");
}
std::wstring control(HWND w, int id) {
    wchar_t b[2048]{};
    DWORD_PTR n{};
    SendMessageTimeoutW(GetDlgItem(w, id), WM_GETTEXT, 2048, (LPARAM)b, SMTO_ABORTIFHUNG, 1000, &n);
    return b;
}
uint64_t micros(HANDLE proc) {
    FILETIME start, end, kernel, user;
    GetProcessTimes(proc, &start, &end, &kernel, &user);
    ULARGE_INTEGER k{}, u{};
    k.LowPart = kernel.dwLowDateTime;
    k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime;
    u.HighPart = user.dwHighDateTime;
    return (k.QuadPart + u.QuadPart) / 10;
}
} // namespace
int wmain(int argc, wchar_t** argv) {
    try {
        check(argc == 3, "Expected app and workspace test directory");
        fs::path root = fs::absolute(argv[2]);
        fs::create_directories(root);
        auto app = root / L"VRCockpitAlign.exe";
        fs::copy_file(argv[1], app, fs::copy_options::overwrite_existing);
        std::wstring cmd = L"\"" + app.wstring() + L"\" --workspace-preview";
        STARTUPINFOW si{sizeof(si)};
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION process{};
        check(CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si,
                             &process),
              "Cannot launch preview");
        Handle proc(process.hProcess), thread(process.hThread);
        // A failed test terminates only the process it created.
        struct Cleanup {
            HANDLE proc;
            ~Cleanup() {
                if (WaitForSingleObject(proc, 0) == WAIT_TIMEOUT)
                    TerminateProcess(proc, 1);
            }
        } cleanup{proc};
        WaitForInputIdle(proc, 3000);
        HWND w = find(process.dwProcessId, L"VRCockpitAlign.Window.1");
        check(w, "Preview window missing");
        check(control(w, 100).find(L"Workspace preview") != std::wstring::npos, "Workspace isolation missing");
        check(control(w, 101).find(L"1 of 7") != std::wstring::npos, "First wizard step missing");
        action(w, 103);
        check(control(w, 101).find(L"Stage tracking") != std::wstring::npos, "Headset setup missing");
        action(w, 103);
        check(control(w, 101).find(L"3 of 7") != std::wstring::npos, "Flight setup missing");
        action(w, 103);
        check(control(w, 101).find(L"3 of 7") != std::wstring::npos &&
                  control(w, 102).find(L"Waiting") != std::wstring::npos,
              "Wizard advanced without real VR");
        action(w, 200);
        auto help = find(process.dwProcessId, L"VRCockpitAlign.Document");
        check(help, "Offline guide did not open");
        check(control(help, 1).find(L"Virtual Desktop") != std::wstring::npos, "Guide text missing");
        SendMessageW(help, WM_CLOSE, 0, 0);
        PROCESS_MEMORY_COUNTERS mem{sizeof(mem)};
        GetProcessMemoryInfo(proc, &mem, sizeof(mem));
        auto before = micros(proc);
        Sleep(2100);
        auto elapsed = micros(proc) - before;
        std::cout << "Workspace preview working set " << mem.WorkingSetSize / 1024 << " KiB, CPU " << elapsed
                  << " us over 2.1 s (one idle observation).\n";
        action(w, 111);
        check(WaitForSingleObject(proc, 2500) == WAIT_OBJECT_0, "Exit did not terminate the app");
        std::cout << "PASS native EXE launch, wizard, absent-hardware gate, embedded help, exit.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
