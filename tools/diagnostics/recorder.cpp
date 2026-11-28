// External same-bitness debugger: survives target faults and never runs game code to dump it.
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <psapi.h>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include "diagnostic_session.h"

static std::ofstream logFile;
static unsigned long long sequence=0;
static std::wstring logPath;
static void Log(const char* kind, const std::string& text, DWORD tid=0) {
    if(logFile.tellp()>=static_cast<std::streamoff>(diagnostics::LogLimit-1024*1024)) {
        logFile.close();
        if(!MoveFileExW(logPath.c_str(),(logPath+L".previous").c_str(),MOVEFILE_REPLACE_EXISTING))ExitProcess(90);
        logFile.open(logPath,std::ios::binary|std::ios::trunc);
    }
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    FILETIME ft; GetSystemTimePreciseAsFileTime(&ft);
    ULARGE_INTEGER u; u.LowPart=ft.dwLowDateTime; u.HighPart=ft.dwHighDateTime;
    logFile << ++sequence << '\t' << q.QuadPart << '\t' << u.QuadPart << '\t' << tid << '\t' << kind << '\t';
    for (unsigned char c:text) {
        if (c=='\n') logFile<<"\\n"; else if(c=='\r')logFile<<"\\r";
        else if(c=='\t')logFile<<"\\t"; else if(c=='\\')logFile<<"\\\\";
        else logFile<<c;
    }
    logFile << '\n'; logFile.flush();
    if (!logFile) ExitProcess(90); // debuggee terminates too: never silently test without capture.
}
static std::string Utf8(const std::wstring& w) {
    int n=WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),nullptr,0,nullptr,nullptr);
    std::string s(n,0); if(n)WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),&s[0],n,nullptr,nullptr); return s;
}
static std::wstring PathOf(HANDLE file) {
    wchar_t p[32768]; DWORD n=GetFinalPathNameByHandleW(file,p,32768,FILE_NAME_NORMALIZED);
    return n && n<32768 ? std::wstring(p,n) : L"<unresolved>";
}
// Enforce the byte ceiling during writes, not just after creating a large file.
static BOOL CALLBACK BoundedDumpIo(PVOID, const PMINIDUMP_CALLBACK_INPUT in, PMINIDUMP_CALLBACK_OUTPUT out) {
    if(in->CallbackType==IoStartCallback){out->Status=S_FALSE;return TRUE;}
    if(in->CallbackType==IoFinishCallback){out->Status=S_OK;return TRUE;}
    if(in->CallbackType==IoWriteAllCallback){
        const auto& io=in->Io;
        if(io.Offset>diagnostics::DumpLimit || io.BufferBytes>diagnostics::DumpLimit-io.Offset){out->Status=HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);return TRUE;}
        LARGE_INTEGER offset;offset.QuadPart=io.Offset;DWORD wrote=0;
        BOOL ok=SetFilePointerEx(io.Handle,offset,nullptr,FILE_BEGIN) && WriteFile(io.Handle,io.Buffer,io.BufferBytes,&wrote,nullptr);
        out->Status=ok && wrote==io.BufferBytes?S_OK:E_FAIL;
    }
    return TRUE;
}
static bool Dump(HANDLE process, DWORD pid, DWORD tid, HANDLE thread,
                 EXCEPTION_RECORD* record, const std::wstring& path) {
    CONTEXT context{}; context.ContextFlags=CONTEXT_ALL;
    if(record && !GetThreadContext(thread,&context)) {Log("dump_error","GetThreadContext="+std::to_string(GetLastError()));return false;}
    EXCEPTION_POINTERS pointers{record,&context};
    MINIDUMP_EXCEPTION_INFORMATION info{tid,&pointers,FALSE};
    HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE){Log("dump_error","CreateFile="+std::to_string(GetLastError()));return false;}
    auto flags=static_cast<MINIDUMP_TYPE>(MiniDumpWithFullMemory|MiniDumpWithHandleData|MiniDumpWithUnloadedModules|
        MiniDumpWithFullMemoryInfo|MiniDumpWithThreadInfo|MiniDumpWithProcessThreadData|MiniDumpIgnoreInaccessibleMemory);
    MINIDUMP_CALLBACK_INFORMATION callback{BoundedDumpIo,nullptr};
    BOOL ok=MiniDumpWriteDump(process,pid,f,flags,record?&info:nullptr,nullptr,&callback);
    if(!ok) {
        Log("dump_fallback","Full memory did not fit or could not be read; retrying with stacks, contexts, modules and referenced memory.");
        LARGE_INTEGER zero{};SetFilePointerEx(f,zero,nullptr,FILE_BEGIN);SetEndOfFile(f);
        flags=static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory|MiniDumpWithUnloadedModules|MiniDumpWithThreadInfo|MiniDumpWithFullMemoryInfo);
        ok=MiniDumpWriteDump(process,pid,f,flags,record?&info:nullptr,nullptr,&callback);
    }
    DWORD error=ok?0:GetLastError(); FlushFileBuffers(f); CloseHandle(f);
    if(!ok)DeleteFileW(path.c_str());
    Log(ok?"dump_complete":"dump_error",Utf8(path)+" error="+std::to_string(error)); return ok!=FALSE;
}
int wmain(int argc,wchar_t** argv) {
    if(argc<4){fwprintf(stderr,L"Usage: recorder.exe target.exe session-directory target-arguments\n");return 2;}
    bool nativeMode=wcscmp(argv[1],L"--native")==0;
    HANDLE sessionMutex=nullptr;
    HANDLE sessionLock=INVALID_HANDLE_VALUE;
    std::wstring exe,dir,cmd;
    if(nativeMode) {
        if(argc!=5)return 2;
        sessionMutex=CreateMutexW(nullptr,TRUE,L"Local\\FreelancerNativeDiagnostics");
        if(!sessionMutex || GetLastError()==ERROR_ALREADY_EXISTS)return 6;
        exe=argv[2];cmd=argv[4];
        diagnostics::fs::path root=argv[3];
        try {
            diagnostics::fs::create_directories(root);
            if(!diagnostics::Prune(root,{},true))throw std::runtime_error("retention");
            ULARGE_INTEGER freeBytes;
            if(!GetDiskFreeSpaceExW(root.c_str(),&freeBytes,nullptr,nullptr) || freeBytes.QuadPart<diagnostics::ActiveReserve)throw std::runtime_error("space");
            SYSTEMTIME t;GetSystemTime(&t);wchar_t name[100];
            swprintf_s(name,L"session-%04u%02u%02uT%02u%02u%02u%03uZ-%lu",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId());
            dir=(root/name).wstring();diagnostics::fs::create_directory(dir);
            std::ofstream marker(diagnostics::fs::path(dir)/L"managed.txt");marker<<"Freelancer native diagnostics v1\n";
            sessionLock=CreateFileW((diagnostics::fs::path(dir)/L"session.lock").c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(sessionLock==INVALID_HANDLE_VALUE)throw std::runtime_error("lock");
        } catch(...) {
            MessageBoxW(nullptr,L"Cannot create the game diagnostic session. Check directory access and free space.",L"Freelancer diagnostics",MB_OK|MB_ICONERROR);return 7;
        }
    } else {
        exe=argv[1];dir=argv[2];cmd=diagnostics::Quote(exe);
        for(int i=3;i<argc;++i)cmd+=L" "+diagnostics::Quote(argv[i]);
    }
    logPath=dir+L"\\recorder.tsv";
    logFile.open(logPath,std::ios::binary);
    if(!logFile)return 3;
    LARGE_INTEGER freq;QueryPerformanceFrequency(&freq);
    {std::ofstream metadata(diagnostics::fs::path(dir)/L"session.txt");
     metadata<<"schema=2\nqpc_frequency="<<freq.QuadPart<<"\npointer_bits="<<sizeof(void*)*8<<"\nrecorder_build="<<__DATE__<<" "<<__TIME__<<"\nexe="<<Utf8(exe)<<"\ncommand="<<Utf8(cmd)<<"\n";}
    Log("session","schema=1 qpc_frequency="+std::to_string(freq.QuadPart)+" pointer_bits="+std::to_string(sizeof(void*)*8));
    SetEnvironmentVariableW(L"FL_PLAYTEST_DIR",dir.c_str());
    // The child inherits this process-local setting when started under the debugger.
    if (!SetEnvironmentVariableW(L"_NO_DEBUG_HEAP", L"1")) {
        Log("launch_error", "_NO_DEBUG_HEAP=" + std::to_string(GetLastError()));
        return 4;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    auto cwd=exe.substr(0,exe.find_last_of(L"\\/"));
    if(!CreateProcessW(exe.c_str(),&cmd[0],nullptr,nullptr,FALSE,DEBUG_ONLY_THIS_PROCESS,nullptr,cwd.c_str(),&si,&pi)) {
        Log("launch_error",std::to_string(GetLastError()));return 4;
    }
    DebugSetProcessKillOnExit(TRUE);
    Log("process","pid="+std::to_string(pi.dwProcessId));
    { std::ofstream pidFile(dir+L"\\pid.txt");pidFile<<pi.dwProcessId; }
    std::map<DWORD,HANDLE> threads;
    bool initialBreakpoint=true,breakPending=false,hangCaptured=false;
    bool firstChanceCaptured=false,asanReportCaptured=false;
    unsigned long long firstChanceDumpsSkipped=0;
    DWORD sampleTime=0,exitCode=0;bool captureFailed=false;
    HANDLE beatMap=nullptr;const volatile LONG* beat=nullptr;
    for(;;){
        DEBUG_EVENT e{};
        if(!WaitForDebugEventEx(&e,200)) {
            if(GetLastError()!=ERROR_SEM_TIMEOUT){Log("debug_error",std::to_string(GetLastError()));captureFailed=true;break;}
        } else {
            DWORD continuation=DBG_CONTINUE;
            switch(e.dwDebugEventCode){
            case CREATE_PROCESS_DEBUG_EVENT:
                threads[e.dwThreadId]=e.u.CreateProcessInfo.hThread;
                Log("module_load",Utf8(PathOf(e.u.CreateProcessInfo.hFile))+" base="+std::to_string(reinterpret_cast<uintptr_t>(e.u.CreateProcessInfo.lpBaseOfImage)),e.dwThreadId);
                if(e.u.CreateProcessInfo.hFile)CloseHandle(e.u.CreateProcessInfo.hFile);
                if(e.u.CreateProcessInfo.hProcess!=pi.hProcess)CloseHandle(e.u.CreateProcessInfo.hProcess);
                break;
            case CREATE_THREAD_DEBUG_EVENT: threads[e.dwThreadId]=e.u.CreateThread.hThread;Log("thread_start","start="+std::to_string(reinterpret_cast<uintptr_t>(e.u.CreateThread.lpStartAddress)),e.dwThreadId);break;
            case EXIT_THREAD_DEBUG_EVENT: Log("thread_exit",std::to_string(e.u.ExitThread.dwExitCode),e.dwThreadId);threads.erase(e.dwThreadId);break; // ContinueDebugEvent closes debug-event handles.
            case LOAD_DLL_DEBUG_EVENT: Log("module_load",Utf8(PathOf(e.u.LoadDll.hFile))+" base="+std::to_string(reinterpret_cast<uintptr_t>(e.u.LoadDll.lpBaseOfDll)),e.dwThreadId);if(e.u.LoadDll.hFile)CloseHandle(e.u.LoadDll.hFile);break;
            case UNLOAD_DLL_DEBUG_EVENT:Log("module_unload",std::to_string(reinterpret_cast<uintptr_t>(e.u.UnloadDll.lpBaseOfDll)),e.dwThreadId);break;
            case OUTPUT_DEBUG_STRING_EVENT:{
                const auto& d=e.u.DebugString;SIZE_T size=SIZE_T(d.nDebugStringLength)*(d.fUnicode?sizeof(wchar_t):1);
                std::vector<char> data(size+sizeof(wchar_t),0);SIZE_T read=0;
                if(ReadProcessMemory(pi.hProcess,d.lpDebugStringData,data.data(),size,&read)){
                    std::string text=d.fUnicode?Utf8(std::wstring(reinterpret_cast<wchar_t*>(data.data()))):std::string(data.data());
                    Log("engine",text,e.dwThreadId);
                    if(text=="ASAN_REPORT_BEGIN\n" && !asanReportCaptured) {
                        asanReportCaptured=true;
                        // Keep the actual sanitizer finding, independently of startup's
                        // handled shadow-memory faults and the first-chance sample.
                        captureFailed |= !Dump(pi.hProcess,pi.dwProcessId,e.dwThreadId,threads[e.dwThreadId],nullptr,dir+L"\\snapshot.dmp");
                    }
                    if(text.find("PLAYTEST_CAPTURE_FAILURE")!=std::string::npos)captureFailed=true;
                } else {Log("read_error",std::to_string(GetLastError()));captureFailed=true;}
                break;}
            case EXCEPTION_DEBUG_EVENT:{
                auto& x=e.u.Exception;auto& r=x.ExceptionRecord;
                std::ostringstream info;info<<"code=0x"<<std::hex<<r.ExceptionCode<<" address=0x"<<reinterpret_cast<uintptr_t>(r.ExceptionAddress)<<std::dec<<" first_chance="<<x.dwFirstChance;
                for(DWORD i=0;i<r.NumberParameters && i<EXCEPTION_MAXIMUM_PARAMETERS;++i)info<<" parameter"<<i<<"="<<r.ExceptionInformation[i];
                Log("exception",info.str(),e.dwThreadId);
                if(r.ExceptionCode==EXCEPTION_BREAKPOINT && initialBreakpoint){initialBreakpoint=false;}
                else if(r.ExceptionCode==0xe0464c01 && x.dwFirstChance){
                    captureFailed |= !Dump(pi.hProcess,pi.dwProcessId,e.dwThreadId,threads[e.dwThreadId],&r,dir+L"\\snapshot.dmp");
                    // Our explicit fatal-error snapshot request; resume the existing error path.
                }
                else if(r.ExceptionCode==EXCEPTION_BREAKPOINT && breakPending){
                    captureFailed |= !Dump(pi.hProcess,pi.dwProcessId,e.dwThreadId,threads[e.dwThreadId],nullptr,dir+L"\\snapshot.dmp");breakPending=false;
                } else if(!x.dwFirstChance){
                    captureFailed |= !Dump(pi.hProcess,pi.dwProcessId,e.dwThreadId,threads[e.dwThreadId],&r,dir+L"\\crash.dmp");
                    continuation=DBG_EXCEPTION_NOT_HANDLED;
                } else {
                    // One pre-filter sample per session. ASan commits shadow pages via
                    // handled access violations; dumping every one stalls startup.
                    // Still log/deliver every exception and always dump second chance.
                    if(r.ExceptionCode==EXCEPTION_ACCESS_VIOLATION || r.ExceptionCode==EXCEPTION_STACK_OVERFLOW ||
                       r.ExceptionCode==EXCEPTION_ILLEGAL_INSTRUCTION || r.ExceptionCode==EXCEPTION_INT_DIVIDE_BY_ZERO ||
                       r.ExceptionCode==0xc0000374 || r.ExceptionCode==0xc0000409) {
                        if(!firstChanceCaptured) {
                            firstChanceCaptured=true;
                            captureFailed |= !Dump(pi.hProcess,pi.dwProcessId,e.dwThreadId,threads[e.dwThreadId],&r,dir+L"\\first-chance.dmp");
                        } else if(++firstChanceDumpsSkipped==1) {
                            Log("first_chance_dump_limit","One sample retained; later first-chance exceptions remain logged and delivered. Unhandled/fatal/report snapshots remain enabled.");
                        }
                    }
                    continuation=DBG_EXCEPTION_NOT_HANDLED;
                }
                break;}
            case EXIT_PROCESS_DEBUG_EVENT:
                exitCode=e.u.ExitProcess.dwExitCode;Log("process_exit",std::to_string(exitCode),e.dwThreadId);
                ContinueDebugEvent(e.dwProcessId,e.dwThreadId,DBG_CONTINUE);goto finished;
            }
            if(!ContinueDebugEvent(e.dwProcessId,e.dwThreadId,continuation)){Log("continue_error",std::to_string(GetLastError()));captureFailed=true;break;}
        }
        DWORD now=GetTickCount();
        if(now-sampleTime>=1000){
            sampleTime=now;
            PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof(memory);
            FILETIME create,exit,kernel,user;
            if(GetProcessMemoryInfo(pi.hProcess,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)) && GetProcessTimes(pi.hProcess,&create,&exit,&kernel,&user)){
                ULARGE_INTEGER k,u;k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
                Log("resources","working_set="+std::to_string(memory.WorkingSetSize)+" private_bytes="+std::to_string(memory.PrivateUsage)+" cpu_kernel_100ns="+std::to_string(k.QuadPart)+" cpu_user_100ns="+std::to_string(u.QuadPart));
            }
            if(!beat){
                wchar_t name[96];swprintf_s(name,L"Local\\FLPlaytestHeartbeat-%lu",pi.dwProcessId);
                beatMap=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
                if(beatMap)beat=static_cast<const volatile LONG*>(MapViewOfFile(beatMap,FILE_MAP_READ,0,0,sizeof(LONG)));
            }
            DWORD age=beat ? now-static_cast<DWORD>(*beat):0;
            if(beat)Log("heartbeat_age_ms",std::to_string(age));
            if(age<30000)hangCaptured=false;
            bool requested=GetFileAttributesW((dir+L"\\request-dump").c_str())!=INVALID_FILE_ATTRIBUTES;
            if(!breakPending && (requested || (age>=30000 && !hangCaptured))){
                Log("snapshot_request",requested?"manual marker":"suspected stall: heartbeat older than 30 seconds; not proof of deadlock");
                if(DebugBreakProcess(pi.hProcess)){breakPending=true;hangCaptured=true;if(requested)DeleteFileW((dir+L"\\request-dump").c_str());}
                else Log("snapshot_error",std::to_string(GetLastError()));
            }
        }
    }
finished:
    // ContinueDebugEvent on process exit closes its debug-event handles.
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if(beat)UnmapViewOfFile(const_cast<const LONG*>(beat));if(beatMap)CloseHandle(beatMap);
    Log("first_chance_dump_summary","sampled="+std::to_string(firstChanceCaptured?1:0)+" skipped="+std::to_string(firstChanceDumpsSkipped));
    Log("capture_end",std::string("capture_failed=")+(captureFailed?"1":"0"));
    logFile.close();
    if(nativeMode) {
        std::ofstream ended(diagnostics::fs::path(dir)/L"finished.txt");ended<<"exit_code="<<exitCode<<" capture_failed="<<captureFailed<<"\n";ended.close();
        diagnostics::Prune(diagnostics::fs::path(dir).parent_path(),dir);
        CloseHandle(sessionLock);
        ReleaseMutex(sessionMutex);CloseHandle(sessionMutex);
    }
    return captureFailed?5:static_cast<int>(exitCode);
}
