#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <vector>
#include <string>

namespace diagnostics {
namespace fs = std::filesystem;
constexpr unsigned long long MiB=1024ull*1024;
constexpr unsigned long long LogLimit=8*MiB;
constexpr unsigned long long DumpLimit=128*MiB;
constexpr unsigned long long StoreLimit=2*1024*MiB;
constexpr unsigned long long ActiveReserve=512*MiB;
constexpr size_t SessionLimit=10;
inline fs::path Root() {
    wchar_t localAppData[MAX_PATH];
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
    const fs::path parent = size && size < MAX_PATH
        ? fs::path(localAppData) : fs::temp_directory_path();
    return parent / L"FreelancerReworked" / L"sessions";
}
inline bool Plain(const fs::path& p) {
    DWORD a=GetFileAttributesW(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
inline unsigned long long Size(const fs::path& p) {
    unsigned long long n=0;
    for(const auto& f:fs::directory_iterator(p)) {
        if(!Plain(f.path()) || !f.is_regular_file()) throw std::runtime_error("Unexpected entry in diagnostic session");
        n+=f.file_size();
    }
    return n;
}
// Only our marked, flat session directories are eligible. Never follow junctions.
inline bool Prune(const fs::path& root, const fs::path& active={}, bool reserve=false) {
    try {
        if(!Plain(root)) return false;
        std::vector<fs::path> sessions;unsigned long long total=0;
        for(const auto& item:fs::directory_iterator(root)) {
            auto p=item.path();auto name=p.filename().wstring();
            if(!item.is_directory() || !Plain(p) || name.rfind(L"session-",0)!=0 || !fs::exists(p/L"managed.txt"))continue;
            std::ifstream marker(p/L"managed.txt");std::string value;std::getline(marker,value);
            if(value!="Freelancer native diagnostics v1")continue;
            total+=Size(p);sessions.push_back(p);
        }
        std::sort(sessions.begin(),sessions.end());
        size_t count=sessions.size();auto limit=StoreLimit-(reserve?ActiveReserve:0);
        auto countLimit=SessionLimit-(reserve?1:0);
        for(const auto& p:sessions) {
            if(count<=countLimit && total<=limit)break;
            if(p==active)continue;
            HANDLE check=CreateFileW((p/L"session.lock").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(check==INVALID_HANDLE_VALUE && GetLastError()==ERROR_SHARING_VIOLATION)continue;
            if(check!=INVALID_HANDLE_VALUE)CloseHandle(check);
            auto n=Size(p);
            // Flat files were checked by Size; resolved parent must still be the managed root.
            if(fs::canonical(p).parent_path()!=fs::canonical(root))return false;
            for(const auto& file:fs::directory_iterator(p))fs::remove(file.path());
            fs::remove(p);total-=n;--count;
        }
        return total<=limit && count<=countLimit;
    } catch(...) { return false; }
}
inline std::wstring Quote(const std::wstring& text) {
    std::wstring result=L"\"";size_t slashes=0;
    for(wchar_t c:text) {
        if(c==L'\\'){++slashes;continue;}
        result.append(slashes*(c==L'"'?2:1),L'\\');slashes=0;
        if(c==L'"')result+=L'\\';result+=c;
    }
    result.append(slashes*2,L'\\');return result+L'"';
}
inline bool StartAutomatically(int& result, const fs::path& root) {
    // The hidden recorder sets this only in the actual game child.
    if(IsDebuggerPresent() && GetEnvironmentVariableW(L"FL_PLAYTEST_DIR",nullptr,0))return false;
    wchar_t exe[MAX_PATH];GetModuleFileNameW(nullptr,exe,MAX_PATH);
    auto helper=fs::path(exe).parent_path()/L"PlaytestRecorder.exe";
    std::wstring command=Quote(helper.wstring())+L" --native "+Quote(exe)+L" "+Quote(root.wstring())+L" "+Quote(GetCommandLineW());
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    if(!CreateProcessW(helper.c_str(),&command[0],nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)) {
        MessageBoxW(nullptr,L"The built-in diagnostic helper could not start. Repair PlaytestRecorder.exe beside freelancer.exe.",L"Freelancer",MB_OK|MB_ICONERROR);
        result=1;return true;
    }
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);result=0;return true;
}
// Keep the temporary path inside this function, outside WinMain's legacy SEH frame.
inline bool StartAutomatically(int& result) { return StartAutomatically(result,Root()); }
}
