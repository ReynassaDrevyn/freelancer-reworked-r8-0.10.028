#pragma once
// Started automatically by the normal executable. Keep current + previous log segment.
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "performance_analyzer.h"

namespace playtest {
inline bool Enabled() {
    static const bool enabled = GetEnvironmentVariableW(L"FL_PLAYTEST_DIR", nullptr, 0) != 0;
    return enabled;
}
struct Sink {
    SRWLOCK lock = SRWLOCK_INIT;
    HANDLE file = INVALID_HANDLE_VALUE;
    unsigned long long sequence = 0;
    bool failed = false;
    wchar_t path[2304]{};
    unsigned long long bytes = 0;
    unsigned long long limit = 8ull * 1024 * 1024;
    Sink() {
        if (!Enabled()) return;
        wchar_t dir[2048], module[MAX_PATH]; HMODULE owner = nullptr;
        GetEnvironmentVariableW(L"FL_PLAYTEST_DIR", dir, 2048);
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&Enabled), &owner);
        GetModuleFileNameW(owner, module, MAX_PATH);
        // Full-rate client frames need two 16 MiB segments for the flight pass.
        // DLL streams remain two 8 MiB segments; total worst case still fits the reserve.
        if (owner == GetModuleHandleW(nullptr)) limit = 16ull * 1024 * 1024;
        const wchar_t* name = wcsrchr(module, L'\\'); name = name ? name + 1 : module;
        swprintf_s(path, L"%s\\trace-%s-%lu.jsonl", dir, name, GetCurrentProcessId());
        file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            failed = true; OutputDebugStringA("PLAYTEST_CAPTURE_FAILURE: cannot open trace file");
        }
        else { LARGE_INTEGER size; if(GetFileSizeEx(file,&size))bytes=size.QuadPart; }
    }
    // OS closes the handle at process exit; avoid static teardown order hazards.
};
inline Sink& GetSink() { static Sink sink; return sink; }
inline LONGLONG SlowThreshold() {
    static const LONGLONG ticks = [] {
        LARGE_INTEGER frequency{};
        QueryPerformanceFrequency(&frequency);
        return (frequency.QuadPart + 499) / 500; // 2 ms, rounded up to a whole tick
    }();
    return ticks;
}

inline void SetInSpace(bool inSpace) {
    if (Enabled())
        SetEnvironmentVariableW(L"FL_PLAYTEST_IN_SPACE", inSpace ? L"1" : nullptr);
}

inline void Event(const char* kind, const char* format, ...) {
    if (!Enabled()) return;
    analyzer::Scope traceScope(analyzer::Id::Trace);
    Sink& s = GetSink();
    if (s.failed) return;
    char message[3072], escaped[18432], line[19000];
    va_list args; va_start(args, format);
    int formatted = vsnprintf(message, sizeof(message), format, args); va_end(args);
    message[sizeof(message)-1] = 0;
    size_t j=0;
    for (const unsigned char* p=reinterpret_cast<const unsigned char*>(message); *p; ++p) {
        if (*p == '"' || *p == '\\') { escaped[j++]='\\'; escaped[j++]=*p; }
        else if (*p < 32 || *p >= 127) { sprintf_s(escaped+j, sizeof(escaped)-j, "\\u%04x", *p); j+=6; }
        else escaped[j++]=*p;
    }
    escaped[j]=0;
    LARGE_INTEGER writeStart;
    QueryPerformanceCounter(&writeStart);
    AcquireSRWLockExclusive(&s.lock);
    LARGE_INTEGER qpc; QueryPerformanceCounter(&qpc);
    FILETIME ft; GetSystemTimePreciseAsFileTime(&ft);
    ULARGE_INTEGER utc; utc.LowPart=ft.dwLowDateTime; utc.HighPart=ft.dwHighDateTime;
    int n=sprintf_s(line, "{\"seq\":%llu,\"qpc\":%lld,\"utc_100ns\":%llu,\"tid\":%lu,\"event\":\"%s\",\"truncated\":%s,\"data\":\"%s\"}\n",
        ++s.sequence, qpc.QuadPart, utc.QuadPart, GetCurrentThreadId(), kind,
        formatted < 0 || formatted >= sizeof(message) ? "true" : "false", escaped);
    DWORD written=0;
    if(n>0 && s.bytes+static_cast<unsigned>(n)>s.limit) {
        CloseHandle(s.file);
        wchar_t previous[2320];swprintf_s(previous,L"%s.previous",s.path);
        if(!MoveFileExW(s.path,previous,MOVEFILE_REPLACE_EXISTING))s.failed=true;
        s.file=CreateFileW(s.path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        s.bytes=0;
        if(s.file==INVALID_HANDLE_VALUE)s.failed=true;
    }
    if (n < 0 || !WriteFile(s.file, line, n, &written, nullptr) || written != DWORD(n)) {
        s.failed=true; OutputDebugStringA("PLAYTEST_CAPTURE_FAILURE: trace write failed");
    }
    s.bytes+=written;
    ReleaseSRWLockExclusive(&s.lock);
    LARGE_INTEGER writeEnd;
    QueryPerformanceCounter(&writeEnd);
    const LONGLONG elapsed = writeEnd.QuadPart - writeStart.QuadPart;
    if (elapsed >= SlowThreshold() && std::strcmp(kind, "slow_scope") != 0) {
        Event("slow_scope", "scope=trace_write start_qpc=%lld elapsed_qpc=%lld event=%s",
              writeStart.QuadPart, elapsed, kind);
    }
}
inline void Heartbeat() {
    if (!Enabled()) return;
    static volatile LONG* beat=[]() -> volatile LONG* {
        wchar_t name[96]; swprintf_s(name,L"Local\\FLPlaytestHeartbeat-%lu",GetCurrentProcessId());
        HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(LONG),name);
        return mapping ? static_cast<volatile LONG*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(LONG))) : nullptr;
    }();
    if (beat) InterlockedExchange(beat, static_cast<LONG>(GetTickCount()));
}
// Slow intervals are emitted as one event and use the shared process QPC clock.
class SlowScope {
    const char* name;
    const char* detail;
    LARGE_INTEGER start{};
    bool active;
public:
    explicit SlowScope(const char* name, const char* detail = nullptr)
        : name(name), detail(detail), active(Enabled()) {
        if (active)
            QueryPerformanceCounter(&start);
    }
    ~SlowScope() {
        if (!active)
            return;
        LARGE_INTEGER end;
        QueryPerformanceCounter(&end);
        const LONGLONG elapsed = end.QuadPart - start.QuadPart;
        if (elapsed >= SlowThreshold())
            Event("slow_scope", "scope=%s start_qpc=%lld elapsed_qpc=%lld detail=%s",
                  name, start.QuadPart, elapsed, detail ? detail : "");
    }
    SlowScope(const SlowScope&) = delete;
    SlowScope& operator=(const SlowScope&) = delete;
};

// Physical file opens get one line during flight, including fast ones.
class FileLoadScope {
    const char* path;
    LARGE_INTEGER start{};
    bool active;
    bool opened = false;
public:
    explicit FileLoadScope(const char* path)
        : path(path), active(Enabled() && GetEnvironmentVariableW(L"FL_PLAYTEST_IN_SPACE", nullptr, 0) != 0) {
        if (active)
            QueryPerformanceCounter(&start);
    }
    void Opened() { opened = true; }
    ~FileLoadScope() {
        if (!active || !opened)
            return;
        LARGE_INTEGER end;
        QueryPerformanceCounter(&end);
        Event("file_load", "start_qpc=%lld elapsed_qpc=%lld path=%s",
              start.QuadPart, end.QuadPart - start.QuadPart, path);
    }
    FileLoadScope(const FileLoadScope&) = delete;
    FileLoadScope& operator=(const FileLoadScope&) = delete;
};

class Scope {
    const char* name; LARGE_INTEGER start{};
public:
    explicit Scope(const char* n):name(n) {
        if (Enabled()) { QueryPerformanceCounter(&start); Event("begin","scope=%s",name); }
    }
    ~Scope() {
        if (Enabled()) { LARGE_INTEGER end; QueryPerformanceCounter(&end); Event("end","scope=%s elapsed_qpc=%lld",name,end.QuadPart-start.QuadPart); }
    }
};
}
