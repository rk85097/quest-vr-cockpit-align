#include "panel.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <sstream>
#include <set>
using namespace alignvr;
namespace {
constexpr wchar_t title[] = L"VR Cockpit Align";
constexpr wchar_t windowClass[] = L"VRCockpitAlign.Window.1";
constexpr UINT trayMsg = WM_APP + 1;
enum Id {
    StatusText = 100,
    Hint,
    Note,
    Next,
    Back,
    Auto,
    Restore,
    Wizard,
    Fine,
    Diagnostic,
    Enable,
    Exit,
    Startup,
    Cancel,
    Mode,
    Confirm,
    Undo,
    Reset,
    StepBtn,
    Left,
    Right,
    Down,
    Up,
    Forward,
    Backward,
    YawL,
    YawR,
    Quick = 200,
    License,
    Repair,
    Uninstall,
    SelectSim,
    TraceExport,
    ExportProfile,
    ImportProfile,
    Rollback,
    Manual,
    Synthetic,
    Modifier,
    StageLink,
    Pause,
    Hide,
    ResetMarker,
    ReviewOrigin,
    HelpClose,
    PreviewRecovery,
    TestRightController,
};
Workflow w;
HWND win{}, helpWindow{};
HFONT font{};
NOTIFYICONDATAW tray{sizeof(tray)};
HMENU toolsMenu{};
int page = -1;
UINT modifier = MOD_CONTROL | MOD_ALT;
std::wstring hotConflict;
bool startup{}, windowReady{}, trayRequested{}, manualKey{}, installed{};
std::set<int> registered;
std::wstring modName() {
    return modifier == (MOD_CONTROL | MOD_SHIFT) ? L"Ctrl+Shift"
           : modifier == (MOD_ALT | MOD_SHIFT)   ? L"Alt+Shift"
                                                 : L"Ctrl+Alt";
}
std::wstring textOf(int id) {
    wchar_t s[4096]{};
    GetDlgItemTextW(win, id, s, 4096);
    return s;
}
void label(int id, const std::wstring& text) {
    if (textOf(id) != text)
        SetDlgItemTextW(win, id, text.c_str());
}
void visible(int id, bool show) {
    ShowWindow(GetDlgItem(win, id), show ? SW_SHOW : SW_HIDE);
}
bool ask(const std::wstring& text) {
    return MessageBoxW(win, text.c_str(), title, MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) == IDYES;
}
void info(const std::wstring& text) {
    MessageBoxW(win, text.c_str(), title, MB_OK | MB_ICONINFORMATION);
}
fs::path pick(bool save, bool executable = false) {
    wchar_t path[32768]{};
    OPENFILENAMEW of{sizeof(of)};
    of.hwndOwner = win;
    of.lpstrFile = path;
    of.nMaxFile = 32768;
    of.lpstrFilter =
        executable ? L"MSFS executable\0FlightSimulator2024.exe\0\0" : L"Calibration profile\0*.json\0\0";
    of.lpstrDefExt = executable ? L"exe" : L"json";
    of.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of))
        return path;
    return {};
}
void prefs(bool read) {
    auto p = w.installation.data / L"preferences.json";
    if (read) {
        if (fs::exists(p))
            try {
                auto j = Json::parse(readFile(p, 16384));
                w.staged = j.value("stageConfirmed", false);
                startup = j.value("startup", false);
                auto m = j.value("modifier", unsigned(MOD_CONTROL | MOD_ALT));
                if (m == (MOD_CONTROL | MOD_ALT) || m == (MOD_CONTROL | MOD_SHIFT) || m == (MOD_ALT | MOD_SHIFT))
                    modifier = m;
                w.paused = j.value("paused", false);
                w.needsRecovery = w.haveProfile && j.value("recovery", false);
            } catch (...) {
                w.paused = true;
                w.note = L"Preferences need review. Automatic alignment paused.";
            }
        return;
    }
    atomicWrite(p,
                Json{{"stageConfirmed", w.staged},
                     {"startup", startup},
                     {"modifier", modifier},
                     {"paused", w.paused},
                     {"recovery", w.needsRecovery}}
                    .dump(2),
                true);
}
void keys() {
    for (auto id : registered)
        UnregisterHotKey(win, id);
    registered.clear();
    hotConflict.clear();
    if (w.sandbox)
        return;
    auto add = [](int id, UINT key, const wchar_t* name) {
        if (RegisterHotKey(win, id, modifier | MOD_NOREPEAT, key))
            registered.insert(id);
        else
            hotConflict += std::wstring(L" ") + name;
    };
    add(Restore, VK_F8, L"Restore");
    add(Pause, VK_F9, L"Pause");
    add(Fine, VK_F10, L"Tune");
    if (w.tuning) {
        add(Left, VK_LEFT, L"Left");
        add(Right, VK_RIGHT, L"Right");
        add(Down, VK_DOWN, L"Down");
        add(Up, VK_UP, L"Up");
        add(Forward, VK_PRIOR, L"Forward");
        add(Backward, VK_NEXT, L"Back");
        add(YawL, VK_HOME, L"Yaw left");
        add(YawR, VK_END, L"Yaw right");
        add(StepBtn, VK_F7, L"Step");
        add(Undo, VK_BACK, L"Undo");
    }
    if (w.tuning || w.step == Step::ManualWait || w.waitingConfirm)
        add(Confirm, VK_RETURN, L"Confirm");
}
LRESULT CALLBACK helpProc(HWND h, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_SIZE) {
        MoveWindow(GetDlgItem(h, 1), 12, 12, LOWORD(b) - 24, HIWORD(b) - 24, TRUE);
        return 0;
    }
    if (m == WM_DESTROY) {
        helpWindow = nullptr;
        return 0;
    }
    return DefWindowProcW(h, m, a, b);
}
void document(int id) {
    if (helpWindow)
        DestroyWindow(helpWindow);
    WNDCLASSW wc{};
    wc.lpfnWndProc = helpProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"VRCockpitAlign.Document";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    helpWindow = CreateWindowExW(
        0, wc.lpszClassName, id == Quick ? L"Quick start — VR Cockpit Align" : L"Third-party notices",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 780, 650, win, nullptr, wc.hInstance, nullptr);
    auto s = wide(std::string(resource(id == Quick ? 103 : 104)));
    std::wstring normalized;
    for (wchar_t ch : s) {
        if (ch == L'\n' && (normalized.empty() || normalized.back() != L'\r'))
            normalized += L'\r';
        normalized += ch;
    }
    HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", normalized.c_str(),
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                12, 12, 725, 555, helpWindow, (HMENU)1, wc.hInstance, nullptr);
    SendMessageW(edit, WM_SETFONT, (WPARAM)font, TRUE);
    ShowWindow(helpWindow, SW_SHOW);
}
void child(int id, const wchar_t* type, const wchar_t* text, int x, int y, int width, int height,
           DWORD style = 0) {
    HWND h = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, x, y, width, height, win,
                             (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
}
void button(int id, const wchar_t* name, int x, int y, int width) {
    child(id, L"BUTTON", name, x, y, width, 30, WS_TABSTOP | BS_PUSHBUTTON);
}
void menu() {
    HMENU bar = CreateMenu();
    toolsMenu = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    for (auto [id, name] : {std::pair{SelectSim, L"Select simulator executable…"},
                            {Repair, L"Repair installation"},
                            {Uninstall, L"Uninstall…"},
                            {Hide, L"Minimize to tray"},
                            {TraceExport, L"Export last trace"},
                            {ResetMarker, L"Record manual reset marker"},
                            {ReviewOrigin, L"Review known stage change…"},
                            {PreviewRecovery, L"Preview recovered reference"},
                            {TestRightController, L"Check right controller tracking"},
                            {ExportProfile, L"Export calibration…"},
                            {ImportProfile, L"Import and verify…"},
                            {Rollback, L"Verify backup…"},
                            {Manual, L"Use stationary manual baseline"},
                            {Synthetic, L"Test transient native reset (parked)"},
                            {Modifier, L"Change hotkey modifier"},
                            {Pause, L"Pause / resume automation"}})
        AppendMenuW(toolsMenu, MF_STRING, id, name);
    AppendMenuW(help, MF_STRING, Quick, L"Quick start");
    AppendMenuW(help, MF_STRING, StageLink, L"VD stage setting reference");
    AppendMenuW(help, MF_STRING, License, L"Third-party notices");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)toolsMenu, L"&Tools");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"&Help");
    SetMenu(win, bar);
}
void controls() {
    font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    child(StatusText, L"STATIC", L"", 18, 14, 655, 65, SS_NOPREFIX);
    child(Hint, L"STATIC", L"", 18, 87, 655, 70, SS_NOPREFIX);
    child(Note, L"STATIC", L"", 18, 162, 655, 60, SS_NOPREFIX);
    button(Next, L"Continue", 18, 225, 260);
    button(Back, L"Back", 287, 225, 85);
    button(Cancel, L"Cancel tuning", 381, 225, 130);
    const wchar_t* moves[] = {L"Left", L"Right", L"Down", L"Up", L"Forward", L"Back", L"Yaw left", L"Yaw right"};
    for (int i = 0; i < 8; i++)
        button(Left + i, moves[i], 18 + i * 82, 268, 78);
    button(StepBtn, L"Step", 18, 305, 145);
    button(Undo, L"Undo", 172, 305, 75);
    button(Reset, L"Reset tuning", 256, 305, 122);
    button(Confirm, L"Confirm", 388, 305, 243);
    child(Auto, L"BUTTON", L"Auto-align on VR entry", 18, 353, 195, 25, WS_TABSTOP | BS_AUTOCHECKBOX);
    child(Startup, L"BUTTON", L"Start with Windows", 225, 353, 175, 25, WS_TABSTOP | BS_AUTOCHECKBOX);
    button(Restore, L"&Restore alignment", 18, 391, 145);
    button(Fine, L"&Fine tune", 173, 391, 110);
    button(Wizard, L"&Setup wizard", 293, 391, 120);
    button(Diagnostic, L"&Diagnostics", 423, 391, 110);
    button(Exit, L"E&xit", 543, 391, 85);
    button(Enable, L"Disable layer", 18, 432, 205);
    button(Quick, L"Quick start", 234, 432, 130);
    button(Hide, L"Minimize to tray", 376, 432, 156);
    menu();
    auto tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, win, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
    for (auto [control, tip] : {std::pair{Restore, L"Apply the saved reference once in the parked captain view."},
                                {Auto, L"Restore once after a new eligible VR entry."},
                                {Fine, L"Adjust the viewpoint in fixed cockpit axes."},
                                {Diagnostic, L"Collect up to ten seconds of XR calls in memory."},
                                {Enable, L"Change only this layer's setting for the next simulator launch."},
                                {Startup, L"Start this utility at Windows sign-in."},
                                {Cancel, L"Discard the pending calibration."},
                                {Confirm, L"Confirm the physical check shown above."},
                                {StepBtn, L"Cycle coarse, fine and ultra-fine adjustment sizes."},
                                {Undo, L"Undo the latest viewpoint change."}}) {
        TOOLINFOW ti{sizeof(ti)};
        ti.hwnd = win;
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.uId = (UINT_PTR)GetDlgItem(win, control);
        ti.lpszText = const_cast<wchar_t*>(tip);
        SendMessageW(tips, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
}
void update() {
    static int keyMode = -1;
    int mode = w.tuning + 2 * (w.step == Step::ManualWait) + 4 * w.waitingConfirm;
    if (keyMode != mode) {
        keys();
        keyMode = mode;
    }
    std::wstring state = w.sandbox              ? L"Workspace preview"
                         : !w.sim.conn          ? L"Waiting for MSFS"
                         : !w.xr.pid            ? L"Waiting for OpenXR layer"
                         : w.xr.unsupported     ? L"Unsupported XR configuration " + wide(w.xr.unknownExtension)
                         : w.xr.spaces != 3     ? L"Waiting for STAGE and VIEW"
                         : !w.live()            ? L"Waiting for focused VR"
                         : !w.sim.eligible()    ? L"Waiting for parked captain view"
                         : w.step != Step::Idle ? L"Alignment transaction in progress"
                         : w.needsRecovery          ? L"Room verification required"
                         : w.lastApplied        ? L"Alignment applied"
                                                : L"Ready";
    auto rt = w.xr.pid ? wide(w.xr.runtime)
                       : (w.configuredRuntime.empty() ? L"unconnected" : w.configuredRuntime + L" (configured)");
    auto aircraft = w.sim.camera.title[0] ? wide(w.sim.camera.title) : L"unknown";
    label(StatusText, state + L"   |   " + (w.paused ? L"Automation paused" : L"VR Cockpit Align") +
                          L"\r\nAircraft: " + aircraft + L"   |   Runtime: " + rt + L"   |   VR entry: " +
                          std::to_wstring(w.xr.entry) + L"   |   Tracking: " +
                          (w.xr.viewTick && GetTickCount64() - w.xr.viewTick < 1000
                               ? (tracked(w.xr.viewFlags) ? L"tracked" : L"inferred")
                               : L"waiting") +
                          L"\r\nCalibration: " +
                          (w.haveProfile ? L"physically verified " + wide(w.profile.verifiedUtc)
                                         : L"awaiting physical verification"));
    if (w.testing)
        page = 5;
    else if (w.tuning)
        page = 4;
    std::wstring hint, next;
    switch (page) {
    case 0:
        hint = L"1 of 7   •   Install and check\r\nSimulator: " +
               (w.simulator.empty() ? L"Select FlightSimulator2024.exe in Tools." : w.simulator.wstring()) +
               (w.sandbox ? L"\r\nWorkspace preview uses local files. Live layer registration requires a Windows "
                            L"installation."
                          : L"\r\nRestart MSFS after installing or enabling this layer.");
        next = L"Continue to headset setup";
        break;
    case 1:
        hint = L"2 of 7   •   Configure Quest 3\r\nVirtual Desktop → Streaming → Advanced Options → Center to "
               L"play space (Stage tracking). Select VDXR in Streamer. Keep hands passthrough, SSW and the same "
               L"room boundary.";
        next = L"I have checked the headset setting";
        break;
    case 2:
        hint = L"3 of 7   •   Prepare the flight\r\nLoad the PMDG 737-800 at a gate, enter VR and select the "
               L"ordinary captain Pilot view. Return any old camera translations to the reproducible default. "
               L"Confirm the detected aircraft title and seat.";
        next = L"Confirm aircraft and captain view";
        break;
    case 3:
        hint = L"4 of 7   •   Approve current alignment\r\nFace parallel to the physical cockpit and press your usual "
               L"Spacebar recenter once. Visually check the result. ";
        hint += w.hasSpaceSample() ? L"The Spacebar pose is ready to approve."
                                   : L"Keep the same head position and heading while approving.";
        next = w.step == Step::ManualWait ? L"Confirm visible manual reset" : L"Use current alignment";
        break;
    case 4:
        hint = L"5 of 7   •   Fine alignment\r\nAlign yaw using the PFD and both ends of the MCP. Adjust the "
               L"viewpoint along fixed cockpit axes. Lean, turn and compare a third point at another depth. Check "
               L"stereo, hands and SSW.";
        next = w.manual || w.synthetic || w.tuningMount ? L"Panels match — start re-entry checks" : L"Panels match — record three buttons";
        break;
    case 5:
        hint = L"6 of 7   •   Verify two new VR entries\r\nExit and re-enter VR, changing head yaw, seat position "
               L"and height. Compare several panel points. Verified entries: " +
               std::to_wstring(w.checks) + L" of 2.";
        if (w.candidate.points) hint += L" On each new entry, open Flight and select Three buttons.";
        next = w.waitingConfirm ? L"I checked this VR entry" : w.canStartPoints(PointMode::Restore) ? L"Start three buttons" : L"Waiting for a distinct VR entry";
        break;
    case 6:
        hint = L"7 of 7   •   Daily use\r\nChoose automatic alignment and Windows startup below. Use " +
               modName() + L"+F8 to restore while parked and " + modName() + L"+F9 to pause.";
        next = L"Finish";
        break;
    default:
        hint = L"Use Restore while parked. Open Setup wizard for calibration or recovery.\r\n" + modName() +
               L"+F8 restores alignment. " + modName() + L"+F9 pauses future automatic requests.";
        break;
    }
    if (w.profile.points && (page < 0 || page == 6))
        hint = L"Daily flight: in the parked captain view, open Flight and select Three buttons. Touch the same centers in order.";
    if (w.pointMode != PointMode::None) {
        hint = w.pointLabel() + L"\r\n";
        const auto seconds = w.pointSeconds();
        hint += w.pointRetry ? L"Select Retry this point." : !seconds ? L"Hold still until the beep." :
            (w.unmatchedRetouches.empty() ? L"Place your finger. " : L"Lift and reseat your finger. ") + std::to_wstring(seconds) + L" s";
        next = w.pointRetry ? L"Retry this point" : L"Measuring fingertip";
    }
    label(Hint, hint);
    label(Note, !hotConflict.empty() ? L"Hotkey conflict:" + hotConflict + L". Change modifier in Tools. " + w.note
                                     : (!w.sim.error.empty() ? w.sim.error : w.note));
    label(Next, next);
    visible(Next, page >= 0 || w.pointRetry);
    EnableWindow(GetDlgItem(win, Next), w.pointMode == PointMode::None || w.pointRetry);
    visible(Back, page > 0 && page < 4);
    visible(Cancel, w.candidateActive || w.testing);
    for (int i = Left; i <= YawR; i++)
        visible(i, w.tuning);
    for (int id : {StepBtn, Undo, Reset})
        visible(id, w.tuning);
    visible(Confirm, w.tuning || w.step == Step::ManualWait || w.waitingConfirm);
    label(Confirm, w.step == Step::ManualWait ? L"Confirm visible reset"
                   : w.waitingConfirm         ? L"Confirm physical check"
                                              : !w.manual && !w.synthetic && !w.tuningMount ? L"Record three buttons" : L"Save candidate");
    label(StepBtn, w.stepSize == 0 ? L"10 mm / 1°" : w.stepSize == 1 ? L"1 mm / 0.1°" : L"0.25 mm / 0.025°");
    SendDlgItemMessageW(win, Auto, BM_SETCHECK, w.haveProfile && w.profile.autoAlign ? BST_CHECKED : BST_UNCHECKED,
                        0);
    SendDlgItemMessageW(win, Startup, BM_SETCHECK, startup ? BST_CHECKED : BST_UNCHECKED, 0);
    EnableWindow(GetDlgItem(win, Auto), w.haveProfile && !w.profile.manual && !w.profile.synthetic);
    label(Enable, installed ? L"Disable layer for next launch" : L"Enable layer for next launch");
    CheckMenuItem(toolsMenu, Manual, MF_BYCOMMAND | (w.manual ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(toolsMenu, Synthetic, MF_BYCOMMAND | (w.synthetic ? MF_CHECKED : MF_UNCHECKED));

}
void cancelTune() {
    if (w.step != Step::Idle) {
        w.fail(L"Transaction cancelled.");
    }
    if (w.tuning && w.sampledBase && w.ready() && w.calibrationEntry == w.entry && !w.undo.empty()) {
        w.k = w.approvedHead;
        w.preview();
    }
    w.canPreviewRecovery = false;
    w.tuning = w.testing = w.candidateActive = w.waitingConfirm = w.resumeCandidate = false;
    page = -1;
    w.note = L"Candidate discarded. Saved calibration retained.";
}
void confirm() {
    if (w.step == Step::ManualWait) {
        w.manualConfirm();
        return;
    }
    if (w.waitingConfirm) {
        w.verify();
        if (!w.testing)
            page = 6;
        return;
    }
    if (w.canStartPoints(PointMode::Restore) && w.testing) {
        w.startPoints(PointMode::Restore);
        return;
    }
    if (w.tuning &&
        (length(add(w.k.position, scale(w.startK.position, -1))) > .25f ||
         angle(w.k.orientation, w.startK.orientation) > rad(15)) &&
        !ask(L"This change exceeds 250 mm or 15 degrees. Does your physical comparison confirm this offset?"))
        return;
    if (w.tuning && ask(L"Do the PFD, both ends of the MCP and a reference at another depth coincide while you "
                        L"lean and turn? Are stereo, hand passthrough and SSW normal?")) {
        if (!w.manual && !w.synthetic && !w.tuningMount) w.startPoints(PointMode::Enroll);
        else w.saveCandidate();
        if (w.testing)
            w.paused = false;
    }
}
void nextPage() {
    if (page == 0) {
        page = 1;
        return;
    }
    if (page == 1) {
        w.staged = true;
        prefs(false);
        page = 2;
        return;
    }
    if (page == 2) {
        if (!w.ready()) {
            w.note = L"Waiting for MSFS, the PMDG captain camera and focused STAGE/VIEW tracking.";
            return;
        }
        if (ask(L"Confirm that " + wide(w.sim.camera.title) + L" is your parked PMDG 737-800 and camera index " +
                std::to_wstring(w.sim.camera.index) + L" is the ordinary captain pilot view.")) {
            w.approvedCamera = w.sim.camera.index;
            page = 3;
        }
        return;
    }
    if (page == 3) {
        if (w.step == Step::ManualWait)
            confirm();
        else
            w.begin(Purpose::Setup);
        return;
    }
    if (page == 4 || page == 5) {
        confirm();
        return;
    }
    page = -1;
}
void capture() {
    if (!w.pid) {
        w.note = L"No live layer. Start the registered simulator in VR to capture XR calls.";
        return;
    }
    auto c = w.command(Op::Trace);
    Status r;
    if (exchange(c, r) && r.reply == Result::Ready)
        w.log(L"Trace armed for 10 seconds. Perform one action now. Choose Tools → Export last trace when "
              L"finished.");
}
void exportTrace() {
    if (!w.xr.traceCount || w.xr.traceRunning) {
        w.note = L"Wait for a completed trace capture.";
        return;
    }
    auto n = std::min<uint64_t>(w.xr.traceCount, 4096);
    Json rows = Json::array();
    auto entry = token(w.xr);
    for (uint64_t i = 0; i < n; i++) {
        auto c = w.command(Op::ReadTrace);
        c.index = i;
        Status r;
        check(exchange(c, r) && r.reply == Result::None && token(r) == entry && r.traceCount == n,
              "Trace expired or changed. Capture again.");
        auto& e = r.trace;
        rows.push_back({{"qpc", e.qpc},
                        {"xrTime", e.time},
                        {"event", int(e.event)},
                        {"detail", e.detail},
                        {"a", e.a},
                        {"b", e.b},
                        {"flags", e.flags},
                        {"pose", poseJson(e.pose)}});
    }
    LARGE_INTEGER hz;
    QueryPerformanceFrequency(&hz);
    Json j = {{"capturedUtc", utc()},
              {"runtime", w.xr.runtime},
              {"runtimeVersion", w.xr.runtimeVersion},
              {"simBuild", w.sim.build},
              {"application", w.xr.app},
              {"aircraft", w.sim.camera.title},
              {"qpcFrequency", hz.QuadPart},
              {"firstUnsupportedExtension", w.xr.unknownExtension},
              {"enabledExtensions", w.xr.extensions},
              {"chainFromThisLayer", w.xr.downstreamLayers},
              {"cameraState", w.sim.camera.state},
              {"viewType", w.sim.camera.type},
              {"pilotIndex", w.sim.camera.index},
              {"session", w.xr.session},
              {"entry", w.xr.entry},
              {"events", std::move(rows)}};
    auto path = w.installation.data / L"diagnostics.json";
    atomicWrite(path, j.dump(), true);
    w.log(L"Trace exported to " + path.wstring());
}
void command(int id) {
    if (w.pointMode != PointMode::None && id != Exit && id != Hide) {
        if (id == Cancel) w.cancelPoints();
        if (id == Next && w.pointRetry) w.retryPoint();
        return;
    }
    if (id >= Left && id <= YawR) {
        int i = id - Left;
        const int signs[] = {-1, 1, -1, 1, -1, 1, 1, -1};
        w.edit(i / 2, signs[i]);
        return;
    }
    switch (id) {
    case Next:
        nextPage();
        break;
    case Back:
        --page;
        break;
    case Confirm:
        confirm();
        break;
    case Wizard:
        if (w.candidateActive)
            cancelTune();
        page = 0;
        w.approvedCamera = -1;
        break;
    case Fine:
        if (w.tuning)
            cancelTune();
        else {
            page = w.staged ? 2 : 1;
            w.resumeCandidate = false;
        }
        break;
    case PreviewRecovery:
        w.previewRecoveredReference();
        break;
    case Restore:
        if (w.profile.points || (w.testing && w.candidate.points)) w.startPoints(PointMode::Restore);
        else w.begin(Purpose::Restore);
        break;
    case Pause:
        if (w.step != Step::Idle && !w.paused)
            w.fail(L"Operation paused.");
        else
            w.paused = !w.paused;
        w.attempt = w.entry;
        w.note =
            w.paused ? L"Automatic alignment paused." : L"Automatic alignment resumes on the next eligible entry.";
        prefs(false);
        break;
    case StepBtn:
        w.stepSize = (w.stepSize + 1) % 3;
        MessageBeep(MB_OK);
        break;
    case Undo:
        if (w.tuning && w.step == Step::Idle && !w.undo.empty()) {
            w.k = w.undo.back();
            w.undo.pop_back();
            w.preview();
        }
        break;
    case Reset:
        if (w.tuning && w.step == Step::Idle) {
            w.undo.push_back(w.k);
            w.k = w.startK;
            w.preview();
        }
        break;
    case Cancel:
        cancelTune();
        break;
    case Auto:
        if (w.haveProfile && !w.profile.manual && !w.profile.synthetic) {
            w.profile.autoAlign = !w.profile.autoAlign;
            w.profile.save(w.profileFile(), false);
            w.attempt = w.entry;
        }
        break;
    case Startup:
        startup = !startup;
        w.installation.startup(startup);
        prefs(false);
        break;
    case Enable:
        w.installation.enabled(!installed);
        installed = !installed;
        w.note = L"Layer setting saved for the next simulator launch.";
        break;
    case Quick:
    case License:
        document(id);
        break;
    case Repair:
        w.installation.install(w.simulator);
        installed = true;
        w.note = L"Verified and repaired installation. Restart the simulator.";
        break;
    case SelectSim: {
        auto p = pick(false, true);
        if (!p.empty()) {
            w.installation.install(p);
            w.simulator = p;
            w.knownBuild = fileVersion(p);
            installed = true;
            w.note = L"Simulator identity saved. Restart MSFS.";
        }
    } break;
    case Uninstall: {
        const auto arg = w.sandbox ? L"--workspace-preview --uninstall" : L"--uninstall";
        check((INT_PTR)ShellExecuteW(win, L"open", module().c_str(), arg, nullptr, SW_SHOWNORMAL) > 32,
              "Could not start the uninstaller");
        DestroyWindow(win);
        break;
    }
    case Diagnostic:
        capture();
        break;
    case TraceExport:
        exportTrace();
        break;
    case ResetMarker:
        w.log(L"Manual reset marker at QPC " + std::to_wstring(w.nextId()) +
              L". Press the simulator binding now.");
        break;
    case ReviewOrigin:
        if (w.stageCandidate && w.haveProfile && w.ready() &&
            ask(L"Use the runtime's measured change of room origin as a candidate? Check your panels and verify "
                L"two entries before saving.")) {
            w.clearPointTarget();
            w.k = w.sessionAnchor;
            w.measuredRoomTarget = w.k;
            w.resumeCandidate = true;
            w.approvedCamera = w.profile.camera;
            page = 3;
        } else
            w.note = L"A known STAGE transition and parked matching session are required.";
        break;
    case TestRightController:
        w.checkMount();
        break;
    case ExportProfile:
        if (w.sandbox) {
            w.note = L"Profile export is available in live use.";
            break;
        }
        if (w.haveProfile) {
            auto path = pick(true);
            if (!path.empty())
                w.profile.save(path);
        }
        break;
    case ImportProfile:
    case Rollback: {
        auto p = id == Rollback ? fs::path(w.profileFile().wstring() + L".bak") : pick(false);
        if (p.empty())
            break;
        auto candidate = Profile::load(p);
        check(w.ready() && w.compatible(candidate),
              "Connect the matching parked simulator, runtime and aircraft first");
        if (ask(L"Is this calibration from the same physical rig and room? Recheck it before replacing the saved "
                L"profile.")) {
            w.clearPointTarget();
            w.k = candidate.k;
            w.manual = candidate.manual;
            w.synthetic = candidate.synthetic;
            w.resumeCandidate = true;
            w.approvedCamera = candidate.camera;
            page = 3;
        }
    } break;
    case Manual:
        if (!w.candidateActive && !w.profile.mount && w.step == Step::Idle) {
            w.manual = !w.manual;
            w.synthetic = false;
        } else
            w.note = L"Cancel the current candidate before changing reset strategy.";
        break;
    case Synthetic:
        if (!w.candidateActive && !w.profile.mount && w.step == Step::Idle &&
            ask(L"Test a transient native reset while parked? This may cause a brief visual jump. Automatic use "
                L"requires separate on-rig qualification.")) {
            w.synthetic = !w.synthetic;
            w.manual = false;
        }
        break;
    case Modifier:
        modifier = modifier == (MOD_CONTROL | MOD_ALT)     ? MOD_CONTROL | MOD_SHIFT
                   : modifier == (MOD_CONTROL | MOD_SHIFT) ? MOD_ALT | MOD_SHIFT
                                                           : MOD_CONTROL | MOD_ALT;
        keys();
        prefs(false);
        break;
    case StageLink:
        ShellExecuteW(win, L"open", L"https://www.passthroughforge.com/getting-started.html", nullptr, nullptr,
                      SW_SHOWNORMAL);
        break;
    case Hide:
        if (w.sandbox)
            ShowWindow(win, SW_MINIMIZE);
        else
            ShowWindow(win, SW_HIDE);
        break;
    case Exit:
        DestroyWindow(win);
        break;
    }
}
void panelAction(const std::string& action) {
    if (action == "checkMount") {
        w.checkMount();
    } else if (action == "applyRoom") {
        w.begin(Purpose::RoomRestore);
    } else if (action == "testFinger") {
        w.startPoints(PointMode::Test);
    } else if (action == "recordPoints") {
        w.startPoints(PointMode::Enroll);
    } else if (action == "usePoints") {
        w.startPoints(PointMode::Restore);
    } else if (action == "retryPoint") {
        w.retryPoint();
    } else if (action == "cancelPoints") {
        w.cancelPoints();
    } else if (action == "saveMount") {
        w.saveMount();
    } else if (action == "removeMount") {
        Profile updated = w.profile;
        updated.mount.reset();
        updated.recovery = true;
        updated.save(w.profileFile());
        w.profile = updated;
        w.needsRecovery = true;
        w.note = L"Controller reference removed. Verify the room before using ordinary stage alignment.";
        prefs(false);
    } else if (action == "start" || action == "fine" || action == "retry") {
        w.staged = true;
        prefs(false);
        w.approvedCamera = w.sim.camera.index;
        if (action == "fine") w.resumeCandidate = false;
        page = 3;
        w.begin(Purpose::Setup);
    } else if (action == "save") {
        w.saveCandidate();
        if (w.testing) w.paused = false;
        prefs(false);
    } else if (action == "verify") {
        w.verify();
        if (!w.testing) page = 6;
        prefs(false);
    } else if (action == "retryVerify") {
        w.paused = false;
        w.begin(Purpose::Verification);
    } else if (action == "manualConfirm") {
        w.manualConfirm();
    } else if (action == "origin") {
        w.clearPointTarget();
        w.k = w.sessionAnchor;
        w.measuredRoomTarget = w.k;
        w.resumeCandidate = true;
        w.approvedCamera = w.profile.camera;
        w.note = L"Room-origin candidate selected. Sit normally and capture a recovery baseline.";
        page = 3;
    } else {
        static constexpr std::pair<std::string_view, Id> commands[] = {
            {"left",Left},{"right",Right},{"up",Up},{"down",Down},{"forward",Forward},{"back",Backward},
            {"yawLeft",YawL},{"yawRight",YawR},{"step",StepBtn},{"undo",Undo},{"reset",Reset},
            {"cancel",Cancel},{"restore",Restore},{"pause",Pause},{"auto",Auto},{"manual",Manual},
            {"previewRecovery",PreviewRecovery},{"trace",Diagnostic},{"export",TraceExport}
        };
        for (auto [name, id] : commands)
            if (action == name) { command(id); break; }
    }
}
void panelRequest(std::string_view bytes) {
    static PanelSession panel;
    try {
        auto reply = panel.receive(bytes, w, panelAction);
        if (!reply.is_null()) {
            w.sim.panelReply(reply.dump(-1, ' ', false, Json::error_handler_t::replace));
        }
    } catch (const Json::exception&) {
        // Ignore malformed messages from incompatible panel versions.
    }
}
LRESULT CALLBACK wnd(HWND h, UINT m, WPARAM a, LPARAM b) {
    try {
        if (m == WM_COMMAND || m == WM_HOTKEY) {
            command(m == WM_COMMAND ? LOWORD(a) : int(a));
            if (IsWindow(h))
                update();
            return 0;
        }
        if (m == simMessage) {
            w.sim.onPanel = panelRequest;
            w.sim.onSpace = [] { w.rememberSpace(); };
            w.sim.dispatch();
            return 0;
        }
        if (m == WM_TIMER) {
            bool recovery = w.needsRecovery, wasPaused = w.paused;
            w.tick(h);
            if (w.needsRecovery != recovery || w.paused != wasPaused)
                prefs(false);
            update();
            SetTimer(h, 1, w.step == Step::Idle ? (w.pid ? 350 : 2000) : 35, nullptr);
            return 0;
        }
        if (m == trayMsg && (b == WM_LBUTTONUP || b == WM_RBUTTONUP)) {
            ShowWindow(h, SW_RESTORE);
            SetForegroundWindow(h);
            return 0;
        }
        if (m == WM_CLOSE) {
            if (w.sandbox)
                DestroyWindow(h);
            else {
                ShowWindow(h, SW_HIDE);
                tray.uFlags = NIF_INFO;
                wcscpy_s(tray.szInfoTitle, title);
                wcscpy_s(tray.szInfo, L"Still running in the tray. Use Exit to stop automation.");
                Shell_NotifyIconW(NIM_MODIFY, &tray);
            }
            return 0;
        }
        if (m == WM_DESTROY) {
            for (auto i : registered)
                UnregisterHotKey(h, i);
            if (!w.sandbox)
                Shell_NotifyIconW(NIM_DELETE, &tray);
            PostQuitMessage(0);
            return 0;
        }
    } catch (const std::exception& e) {
        w.note = wide(e.what());
        if (windowReady)
            label(Note, w.note);
        return 0;
    }
    return DefWindowProcW(h, m, a, b);
}
} // namespace
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args(argv + 1, argv + argc);
    LocalFree(argv);
    auto has = [&](std::wstring_view o) { return std::find(args.begin(), args.end(), o) != args.end(); };
    try {
        const auto here = module().parent_path();
        const bool portableCopy = fs::exists(here / L"workspace-install.json");
        bool preview = has(L"--workspace-preview") || portableCopy || has(L"--install-workspace");
        if (has(L"--install-workspace")) {
            check(argc == 3, "--install-workspace requires a destination inside this project");
            const auto project = fs::weakly_canonical(here.parent_path());
            const auto root = fs::weakly_canonical(fs::absolute(args.back()));
            check(fs::exists(project / L"CMakeLists.txt") && root.parent_path() == project &&
                      root.filename() == L"workspace-install",
                  "Use the workspace-install folder directly inside the project.");
            Installation local;
            local.dir = root / L"1.0";
            local.data = root / L"data";
            local.mock = root / L"registry.json";
            local.install(discoverSim());
            atomicWrite(local.dir / L"workspace-install.json", R"({"workspaceOnly":true})");
            return 0;
        }
        if (preview) {
            w.sandbox = true;
            auto root = portableCopy ? here.parent_path() : here / L"workspace-preview";
            w.installation.dir = portableCopy ? here : root / L"Programs" / L"1.0";
            w.installation.data = root / L"data";
            w.installation.mock = root / L"registry.json";
        }
        if (has(L"--disable-layer")) {
            if (fs::exists(w.installation.manifest()))
                w.installation.enabled(false);
            return 0;
        }
        if (has(L"--uninstall")) {
            if (ask(L"Remove VR Cockpit Align and its layer? Close the app and MSFS first."))
                w.installation.uninstall(ask(L"Delete calibration and logs too? Choose No to retain them."));
            return 0;
        }
        if (has(L"--install-live")) {
            check(!preview, "Use the distribution executable for live installation.");
            w.installation.install(discoverSim());
            return 0;
        }
        if (has(L"--repair")) {
            w.installation.install(discoverSim());
            info(L"Installation repaired. Restart MSFS.");
            return 0;
        }
        if (!preview && _wcsicmp(module().c_str(), w.installation.exe().c_str())) {
            if (fs::exists(w.installation.exe()) && fs::exists(w.installation.manifest()) &&
                fs::exists(w.installation.dll()) &&
                hash(readFile(module(), 64 << 20)) == hash(readFile(w.installation.exe(), 64 << 20))) {
                check((INT_PTR)ShellExecuteW(nullptr, L"open", w.installation.exe().c_str(),
                                             has(L"--diagnostics") ? L"--diagnostics" : L"", nullptr,
                                             SW_SHOWNORMAL) > 32,
                      "Cannot open installed utility");
                return 0;
            }
            if (!ask(L"Install VR Cockpit Align for live VR? This writes the per-user program files, app data and "
                     L"OpenXR registry entry outside the distribution folder. Choose No for a workspace-only "
                     L"preview.")) {
                std::wstring cmd = L"\"" + module().wstring() + L"\" --workspace-preview";
                STARTUPINFOW si{sizeof(si)};
                PROCESS_INFORMATION childProcess{};
                check(CreateProcessW(module().c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                                     &si, &childProcess),
                      "Cannot open preview");
                CloseHandle(childProcess.hThread);
                CloseHandle(childProcess.hProcess);
                return 0;
            }
            w.installation.install(discoverSim());
            auto arg = has(L"--diagnostics") ? L"--diagnostics" : L"";
            check((INT_PTR)ShellExecuteW(nullptr, L"open", w.installation.exe().c_str(), arg, nullptr,
                                         SW_SHOWNORMAL) > 32,
                  "Could not launch installed utility");
            return 0;
        }
        UserSecurity sec;
        Handle mutex(CreateMutexW(&sec.sa, FALSE,
                                  preview ? L"Local\\VRCockpitAlignPreview.1" : L"Local\\VRCockpitAlign.1"));
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            auto other = FindWindowW(windowClass, nullptr);
            if (other) {
                ShowWindow(other, SW_RESTORE);
                SetForegroundWindow(other);
            }
            return 0;
        }
        check(mutex.ok(), "Could not create current-user mutex");
        w.load();
        prefs(true);
        installed = w.installation.enabled();
        page = w.haveProfile ? -1 : 0;
        INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_WIN95_CLASSES};
        InitCommonControlsEx(&icc);
        SetProcessDPIAware();
        WNDCLASSW wc{};
        wc.lpfnWndProc = wnd;
        wc.hInstance = instance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = windowClass;
        RegisterClassW(&wc);
        win = CreateWindowExW(WS_EX_CONTROLPARENT, windowClass, title,
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
                              CW_USEDEFAULT, 710, 545, nullptr, nullptr, instance, nullptr);
        check(win != nullptr, "Could not open window");
        controls();
        windowReady = true;
        keys();
        update();
        tray.hWnd = win;
        tray.uID = 1;
        tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
        tray.uCallbackMessage = trayMsg;
        tray.hIcon = wc.hIcon;
        wcscpy_s(tray.szTip, title);
        if (!preview)
            Shell_NotifyIconW(NIM_ADD, &tray);
        if (!has(L"--tray"))
            ShowWindow(win, SW_SHOW);
        SetTimer(win, 1, 350, nullptr);
        if (has(L"--diagnostics"))
            w.note = L"Enter a parked VR session and click Diagnostics for a bounded capture.";
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(win, &m)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
        }
        return 0;
    } catch (const std::exception& e) {
        info(wide(e.what()));
        return 1;
    }
}
