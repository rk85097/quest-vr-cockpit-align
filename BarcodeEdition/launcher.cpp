#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <stdexcept>
#include "bundle_id.h"
namespace fs = std::filesystem;

static DWORD start(std::wstring cmd, const fs::path& dir, bool wait) {
    STARTUPINFOW info{sizeof(info)};
    PROCESS_INFORMATION proc{};
    if (!CreateProcessW(nullptr,cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,dir.c_str(),&info,&proc))
        throw std::runtime_error("Could not start a bundled tool.");
    CloseHandle(proc.hThread);
    DWORD result=0;
    if (wait) {WaitForSingleObject(proc.hProcess,INFINITE);GetExitCodeProcess(proc.hProcess,&result);}
    CloseHandle(proc.hProcess);
    return result;
}
static std::wstring quote(const fs::path& path) {return L"\""+path.wstring()+L"\"";}

int WINAPI wWinMain(HINSTANCE self,HINSTANCE,LPWSTR,int) {
    try {
        wchar_t name[32768]{};
        if (!GetModuleFileNameW(nullptr,name,32768)) throw std::runtime_error("Missing application directory.");
        auto home=fs::path(name).parent_path(), runtime=home/L"runtime";
        auto dest=runtime/BUNDLE_ID, app=dest/L"CockpitQR.exe", tmp=runtime/L"tmp";
        fs::create_directories(tmp);
        if (!fs::exists(app)) {
            auto stage=runtime/(std::wstring(BUNDLE_ID)+L".unpack-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
            fs::create_directory(stage);
            try {
                auto resource=FindResourceW(self,MAKEINTRESOURCEW(101),RT_RCDATA);
                auto size=SizeofResource(self,resource);
                auto bytes=static_cast<const char*>(LockResource(LoadResource(self,resource)));
                if (!bytes||!size) throw std::runtime_error("Missing application payload.");
                auto archive=stage/L"payload.zip";
                std::ofstream stream(archive,std::ios::binary);
                if (!stream.write(bytes,size)) throw std::runtime_error("Could not write the application beside its EXE.");
                stream.close();
                wchar_t system[MAX_PATH]{};
                GetSystemDirectoryW(system,MAX_PATH);
                if (start(quote(fs::path(system)/L"tar.exe")+L" -xf "+quote(archive)+L" -C "+quote(stage),stage,true))
                    throw std::runtime_error("Could not extract the application files.");
                fs::remove(archive);
                if (!fs::exists(stage/L"CockpitQR.exe")) throw std::runtime_error("Incomplete application payload.");
                if (!MoveFileExW(stage.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH) && !fs::exists(app))
                    throw std::runtime_error("Could not activate the extracted application.");
            } catch (...) {fs::remove_all(stage); throw;}
            if (fs::exists(stage)) fs::remove_all(stage);
        }
        SetEnvironmentVariableW(L"TEMP",tmp.c_str());
        SetEnvironmentVariableW(L"TMP",tmp.c_str());
        SetEnvironmentVariableW(L"COCKPIT_QR_HOME",home.c_str());
        int count=0;
        auto argv=CommandLineToArgvW(GetCommandLineW(),&count);
        bool check=count==2 && std::wstring(argv[1])==L"--self-test";
        LocalFree(argv);
        return start(quote(app)+(check?L" --self-test":L""),home,check);
    } catch (const std::exception& err) {
        MessageBoxA(nullptr,err.what(),"VR Cockpit Align QR",MB_OK|MB_ICONERROR);
        return 1;
    }
}
