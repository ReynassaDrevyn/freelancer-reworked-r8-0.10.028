#include "playtest_trace.h"
#include "diagnostic_session.h"
#include <thread>
#include <vector>
#include <cstring>
__declspec(noinline) void CrashHere() { volatile int* p=nullptr; *p=17; }
static void HandledException() {
    __try { RaiseException(0xe0421001,0,0,nullptr); }
    __except(EXCEPTION_EXECUTE_HANDLER) { playtest::Event("handled","exception handled; no crash dump expected"); }
}
static void HandledAccessViolation() {
    __try { CrashHere(); }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {}
}
int main(int argc,char** argv) {
    if(argc>2) { int result=0;if(diagnostics::StartAutomatically(result,argv[2]))return result; }
    const char* mode=argc>1?argv[1]:"normal";
    playtest::Heartbeat();
    OutputDebugStringA("fixture ANSI diagnostic");
    OutputDebugStringW(L"fixture Unicode diagnostic: \u00e4\u03a9");
    playtest::Event("fixture","quote=\" slash=\\ newline=\n");
    HandledException();
    if(!strcmp(mode,"handledburst") || !strcmp(mode,"burstcrash")) {
        for(int i=0;i<128;++i)HandledAccessViolation();
        OutputDebugStringA("HANDLED_AV_BURST_COMPLETE count=128");
        if(!strcmp(mode,"burstcrash"))CrashHere();
    }
    if(!strcmp(mode,"crash"))CrashHere();
    if(!strcmp(mode,"bigcrash")) {
        void* memory=VirtualAlloc(nullptr,256*1024*1024,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(!memory)return 3;memset(memory,17,256*1024*1024);CrashHere();
    }
    if(!strcmp(mode,"fatal"))RaiseException(0xe0464c01,0,0,nullptr);
    if(!strcmp(mode,"hang"))Sleep(33000);
    if(!strcmp(mode,"snapshot"))Sleep(3000);
    if(!strcmp(mode,"flood")) {
        for(int i=0;i<150000;++i)playtest::Event("flood","record=%d repeated bounded log content for rotation testing",i);
        for(int i=0;i<180000;++i)OutputDebugStringA("bounded engine log rotation fixture - repeated payload to exceed two segments\n");
    }
    std::vector<std::thread> threads;
    for(int t=0;t<4;++t)threads.emplace_back([t](){for(int i=0;i<1000;++i)playtest::Event("concurrent","writer=%d record=%d",t,i);});
    for(auto& t:threads)t.join();
    playtest::Heartbeat();playtest::Event("normal_exit","code=0");return 0;
}
