#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
int wmain(int argc,wchar_t**argv){
    if(argc!=3)return 2;
    HANDLE file=CreateFileW(argv[1],GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    HANDLE mapping=CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr);
    void* base=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);if(!base)return 3;
    PMINIDUMP_DIRECTORY directory;PVOID stream;ULONG size;
    if(!MiniDumpReadDumpStream(base,ThreadListStream,&directory,&stream,&size))return 4;
    auto threads=static_cast<MINIDUMP_THREAD_LIST*>(stream);if(!threads->NumberOfThreads)return 5;
    printf("threads=%lu\n",threads->NumberOfThreads);
    if(MiniDumpReadDumpStream(base,Memory64ListStream,&directory,&stream,&size))
        printf("memory_ranges=%llu\n",static_cast<MINIDUMP_MEMORY64_LIST*>(stream)->NumberOfMemoryRanges);
    else if(MiniDumpReadDumpStream(base,MemoryListStream,&directory,&stream,&size))
        printf("triage_memory_ranges=%lu\n",static_cast<MINIDUMP_MEMORY_LIST*>(stream)->NumberOfMemoryRanges);
    else return 6;
    if(!MiniDumpReadDumpStream(base,ExceptionStream,&directory,&stream,&size)){puts("snapshot_without_exception");return 0;}
    auto exception=*static_cast<MINIDUMP_EXCEPTION_STREAM*>(stream);
    printf("exception=0x%lx thread=%lu context_bytes=%lu\n",exception.ExceptionRecord.ExceptionCode,exception.ThreadId,exception.ThreadContext.DataSize);
    if(exception.ExceptionRecord.ExceptionCode==0xe0464c01 && exception.ThreadContext.DataSize)return 0;
    if(exception.ExceptionRecord.ExceptionCode!=EXCEPTION_ACCESS_VIOLATION || !exception.ThreadContext.DataSize)return 7;
    if(!MiniDumpReadDumpStream(base,ModuleListStream,&directory,&stream,&size))return 8;
    auto modules=static_cast<MINIDUMP_MODULE_LIST*>(stream);
    HANDLE process=GetCurrentProcess();SymSetOptions(SYMOPT_LOAD_LINES|SYMOPT_UNDNAME|SYMOPT_EXACT_SYMBOLS);
    if(!SymInitializeW(process,nullptr,FALSE))return 9;
    auto address=exception.ExceptionRecord.ExceptionAddress;
    for(ULONG i=0;i<modules->NumberOfModules;++i){auto& m=modules->Modules[i];
        if(address>=m.BaseOfImage && address<m.BaseOfImage+m.SizeOfImage){
            if(!SymLoadModuleExW(process,nullptr,argv[2],nullptr,m.BaseOfImage,m.SizeOfImage,nullptr,0))return 10;
            char buffer[sizeof(SYMBOL_INFO)+MAX_SYM_NAME]{};auto symbol=reinterpret_cast<SYMBOL_INFO*>(buffer);
            symbol->SizeOfStruct=sizeof(SYMBOL_INFO);symbol->MaxNameLen=MAX_SYM_NAME;DWORD64 offset;
            if(!SymFromAddr(process,address,&offset,symbol))return 11;
            IMAGEHLP_LINE64 line{};line.SizeOfStruct=sizeof(line);DWORD displacement;
            if(!SymGetLineFromAddr64(process,address,&displacement,&line))return 12;
            printf("symbol=%s source=%s line=%lu\n",symbol->Name,line.FileName,line.LineNumber);
            return strstr(symbol->Name,"CrashHere")?0:13;
        }
    }
    return 14;
}
