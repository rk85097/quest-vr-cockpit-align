#pragma once
#include "storage.hpp"
#include <SimConnect.h>
namespace alignvr {
constexpr UINT simMessage = WM_APP + 2;
#pragma pack(push, 1)
struct CameraData {
    char title[256];
    int state, substate, type, index, onGround;
    double knots;
};
#pragma pack(pop)
static_assert(offsetof(CameraData, knots) == 276 && sizeof(CameraData) == 284);
struct Simulator {
    HANDLE conn{};
    void (*onPanel)(std::string_view){};
    void (*onSpace)(){};
    bool spaceHeld{};
    DWORD inputPackets[7]{};
    DWORD panelSubscription{}, panelPackets[16]{};
    unsigned panelPacketIndex{};
    void panelReply(const std::string& json) {
        if (conn && json.size() < 3000 &&
            SUCCEEDED(SimConnect_CallCommBusEvent(conn, "VRCockpitAlign.State.v1", SIMCONNECT_COMM_BUS_BROADCAST_TO_JS,
                                                   DWORD(json.size() + 1), json.c_str())))
            SimConnect_GetLastSentPacketID(conn, &panelPackets[panelPacketIndex++ % 16]);
    }
    CameraData camera{};
    std::string build, aircraftFile;
    uint64_t received{}, fresh{};
    bool running{}, paused{}, exception{}, dialog{}, dialogKnown{};
    std::wstring error;
    DWORD resetPacket{};
    unsigned freshSerial{};
    ~Simulator() {
        disconnect();
    }
    void disconnect() {
        if (conn)
            SimConnect_Close(conn);
        conn = nullptr;
        spaceHeld = false;
        received = fresh = 0;
        running = false;
        paused = false;
        exception = false;
        dialog = dialogKnown = false;
        build.clear();
        aircraftFile.clear();
    }
    void open(HWND owner) {
        if (conn)
            return;
        auto clientPath = module().parent_path() / L"CockpitSimClient.dll";
        HMODULE client = LoadLibraryExW(clientPath.c_str(), nullptr,
                                        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!client) {
            error = L"Installed SimConnect client or a private Visual C++ runtime is missing. Exit MSFS and use "
                    L"Tools → Repair installation.";
            return;
        }
        // Delay-loaded imports hold their own module reference after the first SDK call.
        struct Release {
            HMODULE h;
            ~Release() {
                FreeLibrary(h);
            }
        } release{client};
        if (FAILED(SimConnect_Open(&conn, "VR Cockpit Align", owner, simMessage, nullptr, 0))) {
            conn = nullptr;
            return;
        }
        panelSubscription = 0;
        std::fill(std::begin(panelPackets), std::end(panelPackets), 0u);
        if (SUCCEEDED(SimConnect_SubscribeToCommBusEvent(conn, 12, "VRCockpitAlign.Request.v1")))
            SimConnect_GetLastSentPacketID(conn, &panelSubscription);
        // Observe only the simulator's Space press. FALSE keeps the user's normal binding active.
        std::fill(std::begin(inputPackets), std::end(inputPackets), 0u);
        auto optionalInput = [&](HRESULT hr, unsigned i) {
            if (SUCCEEDED(hr)) SimConnect_GetLastSentPacketID(conn, &inputPackets[i]);
            return SUCCEEDED(hr);
        };
        if (optionalInput(SimConnect_MapClientEventToSimEvent(conn, 14, ""), 0) &&
            optionalInput(SimConnect_MapClientEventToSimEvent(conn, 15, ""), 1) &&
            optionalInput(SimConnect_AddClientEventToNotificationGroup(conn, 1, 14, FALSE), 2) &&
            optionalInput(SimConnect_AddClientEventToNotificationGroup(conn, 1, 15, FALSE), 3) &&
            optionalInput(SimConnect_MapInputEventToClientEvent_EX1(conn, 1, "VK_SPACE", 14, 0, 15, 0, FALSE), 4) &&
            optionalInput(SimConnect_SetInputGroupPriority(conn, 1, SIMCONNECT_GROUP_PRIORITY_HIGHEST), 5))
            optionalInput(SimConnect_SetInputGroupState(conn, 1, SIMCONNECT_STATE_ON), 6);
        error.clear();
        exception = false;
        bool ok = true;
        auto add = [&](const char* name, const char* unit, SIMCONNECT_DATATYPE ty) {
            ok = SUCCEEDED(SimConnect_AddToDataDefinition(conn, 1, name, unit, ty)) && ok;
        };
        add("TITLE", nullptr, SIMCONNECT_DATATYPE_STRING256);
        for (auto name :
             {"CAMERA STATE", "CAMERA SUBSTATE", "CAMERA VIEW TYPE AND INDEX:0", "CAMERA VIEW TYPE AND INDEX:1"})
            add(name, "Number", SIMCONNECT_DATATYPE_INT32);
        add("SIM ON GROUND", "Bool", SIMCONNECT_DATATYPE_INT32);
        add("GROUND VELOCITY", "Knots", SIMCONNECT_DATATYPE_FLOAT64);
        ok = SUCCEEDED(SimConnect_AddToDataDefinition(conn, 2, "CAMERA REQUEST ACTION", "Enum",
                                                      SIMCONNECT_DATATYPE_INT32)) &&
             ok;
        ok = SUCCEEDED(SimConnect_RequestDataOnSimObject(conn, 1, 1, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                         SIMCONNECT_PERIOD_SECOND)) &&
             ok;
        for (auto ev : {std::pair{1u, "Sim"}, std::pair{2u, "Pause"}, std::pair{3u, "AircraftLoaded"}})
            ok = SUCCEEDED(SimConnect_SubscribeToSystemEvent(conn, ev.first, ev.second)) && ok;
        ok = SUCCEEDED(SimConnect_RequestSystemState(conn, 4, "AircraftLoaded")) && ok;
        ok = SUCCEEDED(SimConnect_RequestSystemState(conn, 5, "Sim")) && ok;
        ok = SUCCEEDED(SimConnect_RequestSystemState(conn, 6, "DialogMode")) && ok;
        if (!ok) {
            exception = true;
            error = L"SimConnect rejected camera or lifecycle definitions.";
        }
    }
    bool readCamera(const SIMCONNECT_RECV_SIMOBJECT_DATA* packet, size_t bytes) {
        constexpr size_t start = offsetof(SIMCONNECT_RECV_SIMOBJECT_DATA, dwData);
        if (bytes < start + sizeof(CameraData) || packet->dwDefineID != 1 || packet->dwDefineCount != 7 ||
            (packet->dwRequestID != 1 && packet->dwRequestID != 2))
            return false;
        memcpy(&camera, &packet->dwData, sizeof(camera));
        camera.title[255] = 0;
        received = GetTickCount64();
        if (packet->dwRequestID == 2) {
            fresh = received;
            ++freshSerial;
        }
        return true;
    }
    void dispatch() {
        SIMCONNECT_RECV* p{};
        DWORD n{};
        while (conn && SUCCEEDED(SimConnect_GetNextDispatch(conn, &p, &n)) && p && n >= sizeof(SIMCONNECT_RECV)) {
            if (p->dwID == SIMCONNECT_RECV_ID_NULL)
                return;
            switch (p->dwID) {
            case SIMCONNECT_RECV_ID_QUIT:
                disconnect();
                return;
            case SIMCONNECT_RECV_ID_OPEN:
                if (n >= sizeof(SIMCONNECT_RECV_OPEN)) {
                    auto d = (SIMCONNECT_RECV_OPEN*)p;
                    build = std::to_string(d->dwApplicationVersionMajor) + "." +
                            std::to_string(d->dwApplicationVersionMinor) + "." +
                            std::to_string(d->dwApplicationBuildMajor) + "." +
                            std::to_string(d->dwApplicationBuildMinor);
                }
                break;
            case SIMCONNECT_RECV_ID_COMM_BUS: {
                constexpr auto start = offsetof(SIMCONNECT_RECV_COMM_BUS, rgData);
                const auto bytes = std::min(n, p->dwSize);
                if (bytes <= start || bytes - start > 512 || !onPanel)
                    break;
                auto d = reinterpret_cast<SIMCONNECT_RECV_COMM_BUS*>(p);
                if (d->uEventID == 12 && d->dwOutOf == 1 && d->dwEntryNumber == 0) {
                    const char* data = reinterpret_cast<const char*>(p) + start;
                    onPanel({data, strnlen_s(data, bytes - start)});
                }
                break;
            }
            case SIMCONNECT_RECV_ID_SIMOBJECT_DATA: {
                readCamera(reinterpret_cast<SIMCONNECT_RECV_SIMOBJECT_DATA*>(p), std::min(n, p->dwSize));
            } break;
            case SIMCONNECT_RECV_ID_EVENT:
                if (n >= sizeof(SIMCONNECT_RECV_EVENT)) {
                    auto d = (SIMCONNECT_RECV_EVENT*)p;
                    if (d->uEventID == 15) spaceHeld = false;
                    if (d->uEventID == 14 && !spaceHeld) {
                        spaceHeld = true;
                        if (onSpace) onSpace();
                    }
                    if (d->uEventID == 1)
                        running = d->dwData != 0;
                    if (d->uEventID == 2)
                        paused = d->dwData != 0;
                }
                break;
            case SIMCONNECT_RECV_ID_EVENT_FILENAME:
                if (n >= sizeof(SIMCONNECT_RECV_EVENT_FILENAME)) {
                    auto d = (SIMCONNECT_RECV_EVENT_FILENAME*)p;
                    if (d->uEventID == 3) {
                        aircraftFile.assign(d->szFileName, strnlen_s(d->szFileName, sizeof(d->szFileName)));
                        received = 0;
                    }
                }
                break;
            case SIMCONNECT_RECV_ID_SYSTEM_STATE:
                if (n >= sizeof(SIMCONNECT_RECV_SYSTEM_STATE)) {
                    auto d = (SIMCONNECT_RECV_SYSTEM_STATE*)p;
                    if (d->dwRequestID == 4)
                        aircraftFile.assign(d->szString, strnlen_s(d->szString, sizeof(d->szString)));
                    if (d->dwRequestID == 5)
                        running = d->dwInteger != 0;
                    if (d->dwRequestID == 6) {
                        dialog = d->dwInteger != 0;
                        dialogKnown = true;
                    }
                }
                break;
            case SIMCONNECT_RECV_ID_EXCEPTION:
                if (n >= sizeof(SIMCONNECT_RECV_EXCEPTION)) {
                    auto d = (SIMCONNECT_RECV_EXCEPTION*)p;
                    if (d->dwSendID && (d->dwSendID == panelSubscription ||
                        std::find(std::begin(inputPackets), std::end(inputPackets), d->dwSendID) != std::end(inputPackets) ||
                        std::find(std::begin(panelPackets), std::end(panelPackets), d->dwSendID) != std::end(panelPackets)))
                        break;
                    exception = true;
                    error = L"SimConnect exception " + std::to_wstring(d->dwException) + L", packet " +
                            std::to_wstring(d->dwSendID) + (d->dwSendID == resetPacket ? L" (reset)" : L"");
                }
                break;
            }
        }
    }
    std::string model() const {
        auto f = aircraftFile;
        std::transform(f.begin(), f.end(), f.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        std::replace(f.begin(), f.end(), '/', '\\');
        if (f.find("\\pmdg 737-800\\") != f.npos || f.find("\\pmdg-aircraft-738\\") != f.npos)
            return "PMDG 737-800";
        return {};
    }
    bool parkedCamera(int index = -1) const {
        return conn && !exception && received &&
               GetTickCount64() - received < 2200 && !model().empty() && camera.title[0] && camera.state == 2 &&
               camera.type == 1 && (camera.substate == 1 || camera.substate == 2) && camera.index != 5 &&
               camera.index >= 0 && (index < 0 || index == camera.index) && camera.onGround &&
               std::isfinite(camera.knots) && std::abs(camera.knots) < 1.;
    }
    bool eligible(int index = -1) const {
        return running && !paused && dialogKnown && !dialog && parkedCamera(index);
    }
    bool refresh() {
        dialogKnown = false;
        return conn && SUCCEEDED(SimConnect_RequestSystemState(conn, 6, "DialogMode")) &&
               SUCCEEDED(SimConnect_RequestDataOnSimObject(conn, 2, 1, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                           SIMCONNECT_PERIOD_ONCE));
    }
    bool reset() {
        if (!eligible() || !fresh || GetTickCount64() - fresh > 500)
            return false;
        int action = 1;
        if (FAILED(SimConnect_SetDataOnSimObject(conn, 2, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT, 0, 0, sizeof(action),
                                                 &action)))
            return false;
        return SUCCEEDED(SimConnect_GetLastSentPacketID(conn, &resetPacket));
    }
};
} // namespace alignvr
