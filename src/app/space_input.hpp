#pragma once
#include <windows.h>
#include <set>

// Key releases arrive even while the headset reader or another window has focus.
// Track only Space, separately for each physical keyboard.
struct SpacePresses {
    std::set<HANDLE> held;

    bool take(const RAWINPUT& input) {
        if (input.header.dwType != RIM_TYPEKEYBOARD || input.data.keyboard.VKey != VK_SPACE)
            return false;
        auto device = input.header.hDevice;
        if (input.data.keyboard.Flags & RI_KEY_BREAK) {
            held.erase(device);
            return false;
        }
        return held.insert(device).second;
    }
};

// A press survives missing frames. A new origin starts a fresh stability window.
struct SpaceSettling {
    ULONGLONG start, stableSince{};
    bool ready(ULONGLONG now, bool live, bool originChanged) {
        if (!live) {
            stableSince = 0;
            return false;
        }
        if (!stableSince || originChanged)
            stableSince = now;
        return now - start >= 500 && now - stableSince >= 250;
    }
};
