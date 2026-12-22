#pragma once
#include "../core/win.hpp"
#include "../core/protocol.hpp"
#include <json.hpp>
#include <fstream>
#include <bcrypt.h>
#include <vector>
#include <atomic>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
namespace alignvr {
using Json = nlohmann::json;
inline std::string readFile(const fs::path& p, size_t limit = 1024 * 1024) {
    auto n = fs::file_size(p);
    check(n <= limit, "File exceeds size limit");
    std::string s(size_t(n), '\0');
    std::ifstream f(p, std::ios::binary);
    check(bool(f.read(s.data(), s.size())), "Cannot read file");
    return s;
}
inline void atomicWrite(const fs::path& p, std::string_view bytes, bool backup = false) {
    fs::create_directories(p.parent_path());
    static std::atomic<unsigned> seq{};
    fs::path temp =
        p.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(++seq) + L".tmp";
    try {
        {
            Handle h(
                CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
            DWORD n{};
            check(h.ok() && WriteFile(h, bytes.data(), DWORD(bytes.size()), &n, nullptr) && n == bytes.size() &&
                      FlushFileBuffers(h),
                  "Could not flush file");
        }
        if (backup && fs::exists(p)) {
            auto bak = p.wstring() + L".bak";
            check(ReplaceFileW(p.c_str(), temp.c_str(), bak.c_str(), 0, nullptr, nullptr),
                  "Could not replace profile with backup");
        } else
            check(MoveFileExW(temp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH),
                  "Could not replace file. Close the app or simulator and retry.");
    } catch (...) {
        DeleteFileW(temp.c_str());
        throw;
    }
}
inline std::string hash(std::string_view bytes) {
    BCRYPT_ALG_HANDLE alg{};
    check(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0, "SHA-256 unavailable");
    BYTE digest[32]{};
    auto r = BCryptHash(alg, nullptr, 0, (PUCHAR)bytes.data(), ULONG(bytes.size()), digest, sizeof(digest));
    BCryptCloseAlgorithmProvider(alg, 0);
    check(r >= 0, "Hash failed");
    constexpr char hex[] = "0123456789abcdef";
    std::string s;
    for (auto d : digest) {
        s += hex[d >> 4];
        s += hex[d & 15];
    }
    return s;
}
inline std::string_view resource(int id, HMODULE mod = GetModuleHandleW(nullptr)) {
    auto res = FindResourceW(mod, MAKEINTRESOURCEW(id), RT_RCDATA);
    check(res != nullptr, "Missing embedded resource");
    auto h = LoadResource(mod, res);
    auto ptr = LockResource(h);
    check(ptr != nullptr, "Invalid resource");
    return {static_cast<const char*>(ptr), SizeofResource(mod, res)};
}
inline Json poseJson(Pose p) {
    return {{"position", {p.position.x, p.position.y, p.position.z}},
            {"quaternion", {p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}}};
}
inline Pose parsePose(const Json& j) {
    auto a = j.at("position").get<std::array<float, 3>>();
    auto b = j.at("quaternion").get<std::array<float, 4>>();
    check(j.at("position").size() == 3 && j.at("quaternion").size() == 4, "Invalid pose dimensions");
    Pose p{{b[0], b[1], b[2], b[3]}, {a[0], a[1], a[2]}};
    check(valid(p), "Invalid room pose");
    p.orientation = unit(p.orientation);
    return p;
}
inline Json vecJson(Vec v) { return {v.x,v.y,v.z}; }
struct MountReference {
    MountPose kind{};
    Pose controller{identity}, target{identity};
};
struct Profile {
    std::optional<MountReference> mount;
    Pose k{identity};
    std::optional<PointReference> points;
    bool verified{}, autoAlign{}, recovery{}, manual{}, synthetic{};
    int camera{-1}, signature{};
    uint64_t runtime{};
    std::string sim, aircraft, app, verifiedUtc, exeBuild;
    Json json() const {
        return {{"schemaVersion", 1},
                {"frame", "STAGE"},
                {"quaternionOrder", "xyzw"},
                {"referenceHead", poseJson(k)},
                {"rightTouchMount", mount ? Json{{"pose", mountNames[unsigned(mount->kind)]},
                    {"controllerInStage", poseJson(mount->controller)}, {"targetInStage", poseJson(mount->target)}} : Json(nullptr)},
                {"threeButtons", points ? Json{{"positions", Json::array({vecJson(points->positions[0]),vecJson(points->positions[1]),vecJson(points->positions[2])})}, {"target", poseJson(points->target)}} : Json(nullptr)},
                {"physicallyVerified", verified},
                {"autoAlign", autoAlign},
                {"needsRecovery", recovery},
                {"cameraIndex", camera},
                {"signature", signature},
                {"simBuild", sim},
                {"runtimeBuild", runtime},
                {"aircraftIdentity", aircraft},
                {"application", app},
                {"executableVersion", exeBuild},
                {"verifiedUtc", verifiedUtc},
                {"strategy", synthetic ? "synthetic-native" : "paired-stage"},
                {"baseline", manual ? "stationary-manual" : "native-reset-reference-create"}};
    }
    static Profile parse(const Json& j) {
        check(j.at("schemaVersion") == 1 && j.at("frame") == "STAGE" && j.at("quaternionOrder") == "xyzw",
              "Incompatible profile");
        Profile p;
        p.k = parsePose(j.at("referenceHead"));
        if (j.contains("rightTouchMount") && !j.at("rightTouchMount").is_null()) {
            const auto& m = j.at("rightTouchMount");
            const auto kind = m.at("pose").get<std::string>();
            const auto found = std::find(std::begin(mountNames) + 1, std::end(mountNames), kind);
            check(found != std::end(mountNames), "Unknown mounted controller pose");
            p.mount = MountReference{static_cast<MountPose>(found - std::begin(mountNames)),
                parsePose(m.at("controllerInStage")), parsePose(m.at("targetInStage"))};
        }
        if (j.contains("threeButtons") && !j.at("threeButtons").is_null()) {
            const auto& ref = j.at("threeButtons");
            PointReference points;
            check(ref.at("positions").size()==3, "Three positions required");
            for (size_t i=0;i<3;++i) {
                const auto& v = ref.at("positions").at(i);
                check(v.is_array() && v.size()==3, "Invalid physical point");
                points.positions[i] = {v.at(0).get<float>(),v.at(1).get<float>(),v.at(2).get<float>()};
            }
            check(goodPoints(points.positions), "Invalid physical button geometry");
            points.target = parsePose(ref.at("target"));
            p.points = points;
        }
        p.verified = j.at("physicallyVerified");
        p.autoAlign = j.at("autoAlign");
        p.recovery = j.at("needsRecovery");
        // A legacy profile that depended on a physical fixture must be verified in the current room.
        if (j.value("dockEachSession", false)) p.recovery = true;
        p.camera = j.at("cameraIndex");
        p.signature = j.at("signature");
        p.sim = j.at("simBuild");
        p.runtime = j.at("runtimeBuild");
        p.aircraft = j.at("aircraftIdentity");
        p.app = j.at("application");
        p.exeBuild = j.at("executableVersion");
        p.verifiedUtc = j.at("verifiedUtc");
        auto strategy = j.at("strategy"), base = j.at("baseline");
        check((strategy == "synthetic-native" || strategy == "paired-stage") &&
                  (base == "native-reset-reference-create" || base == "stationary-manual"),
              "Unknown reset model");
        p.manual = base == "stationary-manual";
        p.synthetic = strategy == "synthetic-native";
        check(!p.points || (!p.manual && !p.synthetic), "Incompatible button reference settings");
        check(!p.mount || (!p.manual && !p.synthetic && !p.points), "Incompatible controller reference settings");
        check(p.verified && p.camera >= 0 && p.camera != 5 && p.camera <= 64 && p.runtime && !p.sim.empty() &&
                  !p.app.empty() && !p.exeBuild.empty() && !p.aircraft.empty() && !p.verifiedUtc.empty() &&
                  (p.manual || p.signature == XR_REFERENCE_SPACE_TYPE_STAGE ||
                   p.signature == XR_REFERENCE_SPACE_TYPE_LOCAL),
              "Incomplete calibration");
        return p;
    }
    static Profile load(const fs::path& path) {
        return parse(Json::parse(readFile(path, 65536)));
    }
    void save(const fs::path& path, bool backup = true) const {
        auto j = json();
        parse(j);
        atomicWrite(path, j.dump(2), backup);
    }
};
inline std::wstring registryString(HKEY hive, const wchar_t* key, const wchar_t* name) {
    wchar_t buf[32768]{};
    DWORD len = sizeof(buf);
    if (RegGetValueW(hive, key, name, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buf, &len) != ERROR_SUCCESS)
        return {};
    return buf;
}
inline std::wstring fileVersion(const fs::path& p) {
    DWORD h{};
    auto n = GetFileVersionInfoSizeW(p.c_str(), &h);
    if (!n)
        return {};
    std::vector<BYTE> buf(n);
    if (!GetFileVersionInfoW(p.c_str(), 0, n, buf.data()))
        return {};
    VS_FIXEDFILEINFO* v{};
    UINT len{};
    if (!VerQueryValueW(buf.data(), L"\\", reinterpret_cast<void**>(&v), &len) || len < sizeof(*v))
        return {};
    return std::to_wstring(HIWORD(v->dwFileVersionMS)) + L"." + std::to_wstring(LOWORD(v->dwFileVersionMS)) +
           L"." + std::to_wstring(HIWORD(v->dwFileVersionLS)) + L"." + std::to_wstring(LOWORD(v->dwFileVersionLS));
}
inline std::vector<DWORD> simPids() {
    std::vector<DWORD> ids;
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W e{sizeof(e)};
    if (snap.ok() && Process32FirstW(snap, &e))
        do {
            if (!_wcsicmp(e.szExeFile, L"FlightSimulator2024.exe"))
                ids.push_back(e.th32ProcessID);
        } while (Process32NextW(snap, &e));
    return ids;
}
inline fs::path processPath(DWORD pid) {
    Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    wchar_t b[32768];
    DWORD n = 32768;
    if (h.ok() && QueryFullProcessImageNameW(h, 0, b, &n))
        return fs::path(std::wstring(b, n));
    return {};
}
inline fs::path discoverSim() {
    for (auto pid : simPids()) {
        auto p = processPath(pid);
        if (!p.empty())
            return p;
    }
    auto steam = registryString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (steam.empty())
        return {};
    std::vector<fs::path> libraries{steam};
    auto cfg = fs::path(steam) / L"steamapps" / L"libraryfolders.vdf";
    if (fs::exists(cfg)) {
        std::istringstream f(readFile(cfg));
        std::string line;
        while (std::getline(f, line))
            if (auto k = line.find("\"path\""); k != line.npos) {
                auto l = line.find('"', k + 6), r = line.find_last_of('"');
                if (l < r)
                    libraries.push_back(wide(line.substr(l + 1, r - l - 1)));
            }
    }
    for (auto lib : libraries) {
        auto dir = lib / L"steamapps";
        auto manifest = dir / L"appmanifest_2537590.acf";
        if (!fs::exists(manifest))
            continue;
        auto s = readFile(manifest);
        auto k = s.find("\"installdir\"");
        if (k == s.npos)
            continue;
        auto l = s.find('"', k + 12), r = s.find('"', l + 1);
        if (l >= r)
            continue;
        auto p = dir / L"common" / wide(s.substr(l + 1, r - l - 1)) / L"FlightSimulator2024.exe";
        if (fs::is_regular_file(p))
            return fs::canonical(p);
    }
    return {};
}
inline std::string utc() {
    SYSTEMTIME t;
    GetSystemTime(&t);
    char b[32];
    sprintf_s(b, "%04u-%02u-%02uT%02u:%02u:%02uZ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return b;
}
} // namespace alignvr
