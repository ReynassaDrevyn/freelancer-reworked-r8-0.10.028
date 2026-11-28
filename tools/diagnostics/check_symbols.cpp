#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
int wmain(int argc,wchar_t**argv){
    if(argc<2)return 2;
    HANDLE process=GetCurrentProcess();SymSetOptions(SYMOPT_EXACT_SYMBOLS|SYMOPT_LOAD_LINES|SYMOPT_UNDNAME|SYMOPT_FAIL_CRITICAL_ERRORS);
    if(!SymInitializeW(process,nullptr,FALSE))return 3;
    for(int i=1;i<argc;++i){
        DWORD64 base=SymLoadModuleExW(process,nullptr,argv[i],nullptr,0,0,nullptr,0);
        IMAGEHLP_MODULEW64 module{};module.SizeOfStruct=sizeof(module);
        if(!base || !SymGetModuleInfoW64(process,base,&module) || module.SymType!=SymPdb || module.PdbUnmatched || module.DbgUnmatched){
            wprintf(L"FAIL %s error=%lu\n",argv[i],GetLastError());return 4;
        }
        wprintf(L"PASS %s age=%lu lines=%d symbols=%lu pdb=%s\n",argv[i],module.PdbAge,module.LineNumbers,module.NumSyms,module.LoadedPdbName);
        if(!module.LineNumbers)return 5;
        SymUnloadModule64(process,base);
    }
    SymCleanup(process);return 0;
}
