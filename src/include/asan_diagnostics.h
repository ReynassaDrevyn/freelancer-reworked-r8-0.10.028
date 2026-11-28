#pragma once
// ASan-only bridge into the existing bounded external recorder. No extra files,
// heap allocation, engine logging or game callbacks while reporting corruption.
#ifdef FL_ASAN
#include <windows.h>
#include <sanitizer/asan_interface.h>
namespace diagnostics {
inline void CaptureAsanReport(const char* report) {
    if(!report)return;
    OutputDebugStringA("ASAN_REPORT_BEGIN\n");
    constexpr size_t Limit=64*1024;
    size_t consumed=0;
    while(consumed<Limit && report[consumed]) {
        char chunk[1024];size_t count=0;
        while(count<sizeof(chunk)-1 && consumed<Limit && report[consumed])chunk[count++]=report[consumed++];
        chunk[count]=0;OutputDebugStringA(chunk);
    }
    if(consumed==Limit)OutputDebugStringA("ASAN_REPORT_TRUNCATED_AT_64_KIB\n");
    OutputDebugStringA("ASAN_REPORT_END\n");
}
inline void InstallAsanReportCapture() { __asan_set_error_report_callback(CaptureAsanReport); }
}
#endif
