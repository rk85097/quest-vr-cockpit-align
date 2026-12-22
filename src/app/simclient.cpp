// The exports in simclient.def resolve against the SDK static library. Keeping its
// dynamic CRT in this private client lets the distribution EXE start on bare Windows.
#include <windows.h>
#include <cwchar>
#include "space_input.hpp"

using SpaceCallback = void (WINAPI *)(DWORD);

static DWORD foregroundSimulator() {
    DWORD pid{};
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return 0;
    wchar_t path[32768];
    DWORD size = ARRAYSIZE(path);
    BOOL ok = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    auto name = ok ? std::wcsrchr(path, L'\\') : nullptr;
    return name && !_wcsicmp(name + 1, L"FlightSimulator2024.exe") ? pid : 0;
}

static LRESULT CALLBACK keyboardMessage(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    static SpacePresses presses;
    if (msg == WM_INPUT) {
        RAWINPUT input{};
        UINT size = sizeof(input);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &input, &size,
                            sizeof(RAWINPUTHEADER)) != UINT(-1) && presses.take(input)) {
            auto notify = reinterpret_cast<SpaceCallback>(GetWindowLongPtrW(window, GWLP_USERDATA));
            DWORD pid = foregroundSimulator();
            if (pid && notify)
                notify(pid);
        }
    } else if (msg == WM_INPUT_DEVICE_CHANGE && wp == GIDC_REMOVAL) {
        presses.held.erase(reinterpret_cast<HANDLE>(lp));
    } else if (msg == WM_DESTROY) {
        RAWINPUTDEVICE remove{1, 6, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&remove, 1, sizeof(remove));
        presses.held.clear();
    }
    return DefWindowProcW(window, msg, wp, lp);
}

// Use the existing UI message pump. No input masking, hooks or polling.
extern "C" HWND WINAPI CockpitListenSpace(SpaceCallback notify) {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = keyboardMessage;
    wc.lpszClassName = L"CockpitQR.Space";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return nullptr;
    HWND window = CreateWindowExW(0, wc.lpszClassName, nullptr, 0, 0, 0, 0, 0,
                                  HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    if (!window)
        return nullptr;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(notify));
    RAWINPUTDEVICE keyboard{1, 6, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, window};
    if (!RegisterRawInputDevices(&keyboard, 1, sizeof(keyboard))) {
        DestroyWindow(window);
        return nullptr;
    }
    return window;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, void*) {
    return TRUE;
}
