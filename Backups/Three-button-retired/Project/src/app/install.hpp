#pragma once
#include "storage.hpp"
#include "../core/protocol.hpp"
namespace alignvr {
constexpr wchar_t layerKey[] = L"Software\\Khronos\\OpenXR\\1\\ApiLayers\\Implicit";
constexpr wchar_t uninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\VRCockpitAlign";
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
struct Installation {
    fs::path dir = installDir(), data = dataDir(), mock, source = module();
    HMODULE bundle = GetModuleHandleW(nullptr);
    static constexpr const wchar_t* dependencies[] = {L"CockpitSimClient.dll", L"msvcp140.dll",
                                                      L"vcruntime140.dll", L"vcruntime140_1.dll"};
    fs::path panelArchive() const { return dir / L"vr-cockpit-align-panel.zip"; }
    fs::path dll() const {
        return dir / L"CockpitAlignLayer.dll";
    }
    fs::path manifest() const {
        return dir / L"layer.json";
    }
    fs::path exe() const {
        return dir / L"VRCockpitAlign.exe";
    }
    void registry(const wchar_t* key, const std::wstring& name, const Json& value) const {
        if (!mock.empty()) {
            Json j = fs::exists(mock) ? Json::parse(readFile(mock)) : Json::object();
            auto k = utf8(key), n = utf8(name);
            if (value.is_null()) {
                if (j.contains(k)) {
                    j[k].erase(n);
                    if (j[k].empty())
                        j.erase(k);
                }
            } else
                j[k][n] = value;
            atomicWrite(mock, j.dump(2));
            return;
        }
        HKEY h{};
        LONG rc = value.is_null() ? RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &h)
                                  : RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, nullptr, 0,
                                                    KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &h, nullptr);
        if (rc == ERROR_FILE_NOT_FOUND && value.is_null())
            return;
        check(rc == ERROR_SUCCESS, "Cannot open user registry");
        if (value.is_null()) {
            rc = RegDeleteValueW(h, name.c_str());
            if (rc == ERROR_FILE_NOT_FOUND)
                rc = ERROR_SUCCESS;
        } else if (value.is_number()) {
            DWORD x = value.get<DWORD>();
            rc = RegSetValueExW(h, name.c_str(), 0, REG_DWORD, (BYTE*)&x, sizeof(x));
        } else {
            auto s = wide(value.get<std::string>());
            rc = RegSetValueExW(h, name.c_str(), 0, REG_SZ, (BYTE*)s.c_str(),
                                DWORD((s.size() + 1) * sizeof(wchar_t)));
        }
        RegCloseKey(h);
        check(rc == ERROR_SUCCESS, "Cannot update user registry");
    }
    void enabled(bool yes) const {
        registry(layerKey, manifest().wstring(), yes ? 0 : 1);
    }
    bool enabled() const {
        if (!mock.empty()) {
            if (!fs::exists(mock))
                return false;
            auto j = Json::parse(readFile(mock));
            return j.contains(utf8(layerKey)) && j[utf8(layerKey)].value(utf8(manifest().wstring()), 1) == 0;
        }
        DWORD v = 1, n = sizeof(v);
        return RegGetValueW(HKEY_CURRENT_USER, layerKey, manifest().c_str(),
                            RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, nullptr, &v, &n) == ERROR_SUCCESS &&
               v == 0;
    }
    void startup(bool yes) const {
        registry(runKey, L"VRCockpitAlign",
                 yes ? Json(utf8(L"\"" + exe().wstring() + L"\" --tray")) : Json(nullptr));
    }
    void guard() const {
        for (auto p : {dir, dir.parent_path(), dll(), manifest(), exe(), panelArchive()}) {
            DWORD a = GetFileAttributesW(p.c_str());
            check(a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_REPARSE_POINT),
                  "Install path contains a reparse point");
        }
        for (auto name : dependencies) {
            auto p = dir / name;
            DWORD a = GetFileAttributesW(p.c_str());
            check(a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_REPARSE_POINT),
                  "Client path contains a reparse point");
        }
        if (fs::exists(dll())) {
            Handle h(
                CreateFileW(dll().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr));
            check(h.ok(), "The layer is in use. Exit MSFS and other XR applications before repair or removal.");
        }
    }
    std::vector<fs::path> olderRegistrations() const {
        std::vector<fs::path> owned;
        if (!mock.empty())
            return owned;
        for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
            HKEY h{};
            if (RegOpenKeyExW(root, layerKey, 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS)
                continue;
            struct Close {
                HKEY h;
                ~Close() {
                    RegCloseKey(h);
                }
            } close{h};
            for (DWORD i = 0;; i++) {
                wchar_t name[32768];
                DWORD n = 32768;
                auto rc = RegEnumValueW(h, i, name, &n, nullptr, nullptr, nullptr, nullptr);
                if (rc == ERROR_NO_MORE_ITEMS)
                    break;
                if (rc != ERROR_SUCCESS)
                    throw std::runtime_error("Cannot inspect OpenXR registration");
                fs::path path = std::wstring(name, n);
                if (path == manifest() && root == HKEY_CURRENT_USER)
                    continue;
                if (!path.is_absolute() || path.extension() != L".json")
                    continue;
                bool matches = false;
                try {
                    auto j = Json::parse(readFile(path, 65536));
                    matches = j.at("api_layer").at("name") == layerName;
                } catch (...) {
                }
                if (!matches)
                    continue;
                check(root == HKEY_CURRENT_USER && path.parent_path().parent_path() == dir.parent_path() &&
                          path.filename() == L"layer.json",
                      "Another installation registers this layer name. Remove the duplicate with its installer "
                      "first.");
                owned.push_back(path);
            }
        }
        return owned;
    }
    void install(fs::path sim) const {
        guard();
        auto older = olderRegistrations();
        if (!sim.empty())
            check(!_wcsicmp(sim.filename().c_str(), L"FlightSimulator2024.exe") && fs::is_regular_file(sim) &&
                      !fileVersion(sim).empty(),
                  "Select the installed MSFS 2024 executable");
        auto embedded = [&](int id) { return resource(id, bundle); };
        auto hashes = Json::parse(embedded(105));
        for (auto [id, key] : {std::pair{101, "layer"}, {102, "manifest"}, {103, "guide"}, {104, "licenses"}})
            check(hash(embedded(id)) == hashes.at(key).get<std::string>(), "Embedded resource integrity failed");
        auto j = Json::parse(embedded(102));
        j["api_layer"]["library_path"] = utf8(dll().wstring());
        fs::create_directories(dir);
        auto put = [](const fs::path& path, std::string_view b) {
            if (!fs::exists(path) || readFile(path, 64 * 1024 * 1024) != b)
                atomicWrite(path, b);
        };
        auto preflight = [](const fs::path& p, std::string_view expected) {
            if (!fs::exists(p) || hash(readFile(p, 64 << 20)) == expected)
                return;
            Handle h(CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr));
            check(h.ok(), "An installed binary is in use. Exit the utility and MSFS, then retry.");
        };
        if (_wcsicmp(source.c_str(), exe().c_str()))
            preflight(exe(), hash(readFile(source, 64 << 20)));
        for (unsigned i = 0; i < std::size(dependencies); i++) {
            auto expected = hashes.at(std::to_string(106 + i)).get<std::string>();
            check(hash(embedded(106 + i)) == expected, "Embedded client failed integrity verification");
            preflight(dir / dependencies[i], expected);
        }
        for (unsigned i = 0; i < std::size(dependencies); i++) {
            auto payload = embedded(106 + i);
            const auto expected = hashes.at(std::to_string(106 + i)).get<std::string>();
            auto path = dir / dependencies[i];
            put(path, payload);
            check(hash(readFile(path, 16 << 20)) == expected,
                  "Installed client file failed integrity verification");
        }
        const auto panel = embedded(110);
        check(hash(panel) == hashes.at("110").get<std::string>(), "Embedded toolbar package failed integrity verification");
        put(panelArchive(), panel);
        put(dll(), embedded(101));
        put(manifest(), j.dump(2));
        if (_wcsicmp(source.c_str(), exe().c_str()))
            put(exe(), readFile(source, 64 * 1024 * 1024));
        check(hash(readFile(dll(), 16 * 1024 * 1024)) == hashes.at("layer").get<std::string>(),
              "Installed DLL failed verification");
        if (!sim.empty())
            registry(registryKey, L"Simulator", utf8(fs::canonical(sim).wstring()));
        registry(uninstallKey, L"DisplayName", "VR Cockpit Align");
        registry(uninstallKey, L"DisplayVersion", "1.0");
        registry(uninstallKey, L"DisplayIcon", utf8(exe().wstring()));
        registry(uninstallKey, L"UninstallString", utf8(L"\"" + exe().wstring() + L"\" --uninstall"));
        enabled(true);
        for (auto& path : older)
            registry(layerKey, path.wstring(), nullptr);
    }
    void finishAfterExit() const {
        // The Windows loader holds the running image open. A hidden, noninteractive OS
        // process waits for this PID and removes the exact installation file. Paths
        // are passed as data, never interpolated into shell source.
        check(!_wcsicmp(module().c_str(), exe().c_str()),
              "Close other copies of the utility before uninstalling.");
        wchar_t system[MAX_PATH]{};
        check(GetSystemDirectoryW(system, MAX_PATH) != 0, "Cannot locate Windows system tools");
        fs::path shell = fs::path(system) / L"WindowsPowerShell" / L"v1.0" / L"powershell.exe";
        auto path = exe().wstring();
        auto checksum = wide(hash(readFile(exe(), 64 << 20)));
        auto pid = std::to_wstring(GetCurrentProcessId());
        check(SetEnvironmentVariableW(L"VRCALIGN_REMOVE_IMAGE", path.c_str()) &&
                  SetEnvironmentVariableW(L"VRCALIGN_REMOVE_HASH", checksum.c_str()) &&
                  SetEnvironmentVariableW(L"VRCALIGN_WAIT_PID", pid.c_str()),
              "Cannot prepare final cleanup");
        const wchar_t script[] = LR"PS(-NoLogo -NoProfile -NonInteractive -Command "$ErrorActionPreference='Stop'
$p=[IO.Path]::GetFullPath($env:VRCALIGN_REMOVE_IMAGE)
if([IO.Path]::GetFileName($p) -ne 'VRCockpitAlign.exe'){exit 2}
try{$owner=[Diagnostics.Process]::GetProcessById([int]$env:VRCALIGN_WAIT_PID); if(!$owner.WaitForExit(15000)){exit 3}}catch [ArgumentException]{}
if(![IO.File]::Exists($p)){exit}
$dir=[IO.Path]::GetDirectoryName($p)
if(([IO.File]::GetAttributes($p) -band [IO.FileAttributes]::ReparsePoint) -or ([IO.File]::GetAttributes($dir) -band [IO.FileAttributes]::ReparsePoint)){exit 4}
$stream=[IO.File]::OpenRead($p)
$sha=[Security.Cryptography.SHA256]::Create()
try{$digest=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')}finally{$sha.Dispose();$stream.Dispose()}
if($digest -ne $env:VRCALIGN_REMOVE_HASH){exit 5}
for($i=0;$i -lt 30;$i++){try{[IO.File]::Delete($p);break}catch [IO.IOException]{[Threading.Thread]::Sleep(100)}}
if([IO.File]::Exists($p)){exit 6}
foreach($d in @($dir,[IO.Path]::GetDirectoryName($dir))){try{[IO.Directory]::Delete($d,$false)}catch [IO.IOException]{}}
")PS";
        std::wstring args = L"\"" + shell.wstring() + L"\" " + script;
        STARTUPINFOW si{sizeof(si)};
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION child{};
        BOOL ok = CreateProcessW(shell.c_str(), args.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                                 nullptr, &si, &child);
        SetEnvironmentVariableW(L"VRCALIGN_REMOVE_IMAGE", nullptr);
        SetEnvironmentVariableW(L"VRCALIGN_REMOVE_HASH", nullptr);
        SetEnvironmentVariableW(L"VRCALIGN_WAIT_PID", nullptr);
        check(ok,
              "Close the utility and run Uninstall from the distribution EXE to remove the remaining executable.");
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }
    void uninstall(bool removeProfile) const {
        guard();
        registry(layerKey, manifest().wstring(), nullptr);
        startup(false);
        registry(registryKey, L"Simulator", nullptr);
        for (auto n : {L"DisplayName", L"DisplayVersion", L"DisplayIcon", L"UninstallString"})
            registry(uninstallKey, n, nullptr);
        if (mock.empty()) {
            for (auto key : {uninstallKey, registryKey}) {
                HKEY h{};
                if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS)
                    continue;
                DWORD values{}, subkeys{};
                auto rc = RegQueryInfoKeyW(h, nullptr, nullptr, nullptr, &subkeys, nullptr, nullptr, &values,
                                           nullptr, nullptr, nullptr, nullptr);
                RegCloseKey(h);
                if (rc == ERROR_SUCCESS && !values && !subkeys)
                    RegDeleteKeyExW(HKEY_CURRENT_USER, key, KEY_WOW64_64KEY, 0);
            }
        }
        for (auto n : dependencies) {
            auto p = dir / n;
            if (fs::exists(p))
                check(DeleteFileW(p.c_str()),
                      "Close the simulator client and run Uninstall from the distribution executable.");
        }
        if (!mock.empty() && fs::exists(dir / L"workspace-install.json"))
            fs::remove(dir / L"workspace-install.json");
        for (auto p : {manifest(), dll(), panelArchive()})
            if (fs::exists(p))
                check(DeleteFileW(p.c_str()), "Could not remove installed layer files");
        if (removeProfile)
            for (auto n : {L"profile.json", L"profile.json.bak", L"preferences.json", L"preferences.json.bak",
                           L"events.log", L"events.previous.log", L"diagnostics.json", L"diagnostics.json.bak",
                           L"candidate.json"})
                fs::remove(data / n);
        if (removeProfile && fs::exists(data) && fs::is_empty(data))
            fs::remove(data);
        if (fs::exists(exe()) && !DeleteFileW(exe().c_str())) {
            finishAfterExit();
            return;
        }
        if (fs::exists(dir) && fs::is_empty(dir))
            fs::remove(dir);
        if (fs::exists(dir.parent_path()) && fs::is_empty(dir.parent_path()))
            fs::remove(dir.parent_path());
    }
};
} // namespace alignvr
