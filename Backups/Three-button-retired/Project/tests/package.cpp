#include "../src/app/install.hpp"
#include <iostream>
using namespace alignvr;
namespace {
struct PrivateHive {
    HKEY hive{};
    HKEY root{};
    PrivateHive(const fs::path& path, HKEY key) : root(key) {
        check(RegLoadAppKeyW(path.c_str(), &hive, KEY_ALL_ACCESS, REG_PROCESS_APPKEY, 0) == ERROR_SUCCESS,
              "Cannot load private workspace hive");
        check(RegOverridePredefKey(root, hive) == ERROR_SUCCESS, "Cannot isolate process registry");
    }
    ~PrivateHive() {
        RegOverridePredefKey(root, nullptr);
        RegCloseKey(hive);
    }
};
bool enumerated(HMODULE loader) {
    auto enumerate = (PFN_xrEnumerateApiLayerProperties)GetProcAddress(loader, "xrEnumerateApiLayerProperties");
    check(enumerate != nullptr, "Loader export missing");
    uint32_t n{};
    check(XR_SUCCEEDED(enumerate(0, &n, nullptr)), "Loader count failed");
    std::vector<XrApiLayerProperties> props(n, {XR_TYPE_API_LAYER_PROPERTIES});
    if (n)
        check(XR_SUCCEEDED(enumerate(n, &n, props.data())), "Loader enumeration failed");
    return std::any_of(props.begin(), props.end(), [](auto& p) { return !strcmp(layerName, p.layerName); });
}
} // namespace
int wmain(int argc, wchar_t** argv) {
    try {
        if (argc == 2 && !wcscmp(argv[1], L"--self-remove-fixture")) {
            Installation fixture;
            fixture.dir = module().parent_path();
            check(fixture.dir.filename() == L"self-remove-fixture", "Invalid fixture directory");
            fixture.data = fixture.dir.parent_path() / L"fixture-data";
            fixture.mock = fixture.dir.parent_path() / L"fixture-registry.json";
            fixture.uninstall(false);
            return 0;
        }
        check(argc == 3, "PackageTests expects EXE and isolated root");
        auto root = fs::absolute(argv[2]);
        fs::create_directories(root);
        auto sim = discoverSim();
        Installation i;
        i.dir = root / L"Programs" / L"1.0";
        i.data = root / L"data";
        i.source = fs::absolute(argv[1]);
        i.bundle = LoadLibraryExW(i.source.c_str(), nullptr,
                                  LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        check(i.bundle != nullptr, "Cannot read application resources");
        PrivateHive user(root / L"user.hiv", HKEY_CURRENT_USER),
            machine(root / L"machine.hiv", HKEY_LOCAL_MACHINE);
        i.registry(layerKey, L"Unrelated disabled manifest", 1);
        i.install(sim);
        check(hash(readFile(i.panelArchive())) == hash(resource(110, i.bundle)), "Toolbar zip not extracted intact");
        check(i.enabled(), "Enabled registration missing");
        auto manifest = Json::parse(readFile(i.manifest()));
        check(manifest["api_layer"]["library_path"] == utf8(i.dll().wstring()), "Manifest path mismatch");
        check(hash(readFile(i.source, 16 << 20)) == hash(readFile(i.exe(), 16 << 20)),
              "Installed application differs");
        HMODULE loader{};
        if (!sim.empty()) {
            auto path = sim.parent_path() / L"openxr_loader.dll";
            loader = LoadLibraryExW(path.c_str(), nullptr,
                                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
            check(loader != nullptr, "Cannot open actual simulator OpenXR loader");
            bool seen = enumerated(loader);
            std::wcout << L"Simulator " << sim << L" " << fileVersion(sim) << L", loader " << fileVersion(path)
                       << L", private HKCU discovery " << (seen ? L"yes" : L"no") << L"\n";
            if (!seen) {
                // An elevated test process may legitimately ignore HKCU. Test explicit enumeration independently.
                HANDLE h{};
                OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &h);
                Handle token(h);
                TOKEN_ELEVATION e{};
                DWORD bytes{};
                check(GetTokenInformation(h, TokenElevation, &e, sizeof(e), &bytes) && e.TokenIsElevated,
                      "Installed loader did not discover HKCU manifest");
                std::cout << "HKCU enumeration requires a standard-user process.\n";
            }
        } else
            std::cout << "Live MSFS loader discovery NOT RUN: simulator not found.\n";
        HMODULE lib = LoadLibraryExW(i.dll().c_str(), nullptr,
                                     LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        check(lib && GetProcAddress(lib, "xrNegotiateLoaderApiLayerInterface"), "Invalid layer binary");
        bool blocked = false;
        try {
            i.install(sim);
        } catch (...) {
            blocked = true;
        }
        check(blocked, "Mapped DLL repair allowed");
        blocked = false;
        try {
            i.uninstall(false);
        } catch (...) {
            blocked = true;
        }
        check(blocked && i.enabled(), "Mapped DLL uninstall changed registration");
        FreeLibrary(lib);
        atomicWrite(i.data / L"profile.json", "retain-on-upgrade");
        i.install(sim);
        check(hash(readFile(i.panelArchive())) == hash(resource(110, i.bundle)), "Toolbar zip not extracted intact");
        check(readFile(i.data / L"profile.json") == "retain-on-upgrade", "Upgrade lost profile");
        i.enabled(false);
        check(!i.enabled() && (!loader || !enumerated(loader)), "Disable failed");
        i.enabled(true);
        i.startup(true);
        check(registryString(HKEY_CURRENT_USER, runKey, L"VRCockpitAlign").find(i.exe().wstring()) !=
                  std::wstring::npos,
              "Startup path missing");
        atomicWrite(i.dll(), "damaged");
        i.install(sim);
        check(hash(readFile(i.panelArchive())) == hash(resource(110, i.bundle)), "Toolbar zip not extracted intact");
        check(hash(readFile(i.dll(), 16 << 20)) == hash(resource(101, i.bundle)), "Repair failed");
        i.uninstall(false);
        check(!fs::exists(i.exe()) && !fs::exists(i.panelArchive()) && fs::exists(i.data / L"profile.json"), "Uninstall failed");
        DWORD d{}, n = sizeof(d);
        check(RegGetValueW(HKEY_CURRENT_USER, layerKey, L"Unrelated disabled manifest", RRF_RT_REG_DWORD, nullptr,
                           &d, &n) == ERROR_SUCCESS &&
                  d == 1,
              "Unrelated registry entry changed");
        check(!i.enabled() && registryString(HKEY_CURRENT_USER, runKey, L"VRCockpitAlign").empty(),
              "Residual registration");
        i.install(sim);
        i.uninstall(true);
        check(!fs::exists(i.data / L"profile.json"), "Data removal failed");
        auto fixtureDir = root / L"self-remove-fixture";
        fs::create_directories(fixtureDir);
        auto fixture = fixtureDir / L"VRCockpitAlign.exe";
        fs::copy_file(module(), fixture, fs::copy_options::overwrite_existing);
        std::wstring cmd = L"\"" + fixture.wstring() + L"\" --self-remove-fixture";
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION child{};
        check(CreateProcessW(fixture.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                             root.c_str(), &si, &child),
              "Cannot launch self-removal fixture");
        Handle proc(child.hProcess), thread(child.hThread);
        DWORD code{};
        check(WaitForSingleObject(proc, 5000) == WAIT_OBJECT_0 && GetExitCodeProcess(proc, &code) && code == 0,
              "Uninstall coordinator failed");
        for (int retry = 0; retry < 100 && fs::exists(fixture); retry++)
            Sleep(50);
        check(!fs::exists(fixture), "Running uninstaller failed to remove its own executable");
        if (loader)
            FreeLibrary(loader);
        FreeLibrary(i.bundle);
        std::cout << "PASS actual Windows APIs, isolated HKCU/HKLM files, fresh install, enable, disable, repair, "
                     "mapped DLL protection, upgrade, uninstall.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
