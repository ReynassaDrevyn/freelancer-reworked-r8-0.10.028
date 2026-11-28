#pragma once
#include "analyzer_detail.h"
#include "analyzer_memory.h"
namespace analyzer {
enum class Action : uint32_t {Overview=1,Focused,Stop,Export,Arm,Bookmark,Scene,Settings,Toggle,Stacks};
struct Request {uint32_t action=0,seconds=0;uint64_t value=0;char text[128]{};};
constexpr unsigned ViewEvents=2048,Bookmarks=32;
struct Bookmark {uint64_t qpc=0,frame=0;char text[96]{};};
struct ViewSnapshot {
    uint32_t version=1,bytes=sizeof(ViewSnapshot);
    DetailSnapshot detail{};
    MemorySnapshot memory{};
    uint64_t controlSerial=0,lastAction=0,lastSuccess=0,requestDrops=0;
    uint64_t startQpc=0,endQpc=0,triggerQpc=0,thresholdMs=50;
    uint64_t buildIdentity=0,architecture=sizeof(void*)*8;
    uint64_t eventCount=0,omittedEvents=0,bookmarkCount=0,bookmarkDrops=0;
    char scene[128]{},settings[128]{};
    Bookmark bookmarks[Bookmarks]{};
    Event events[ViewEvents]{};
};
}
extern "C" {
// Bounded queue. False means busy/full/invalid; it never waits for disk or UI.
FL_ANALYZER_API bool __cdecl FlAnalyzerRequest(const analyzer::Request*,uint32_t);
// Nonblocking snapshot: false retains the caller's previous immutable view.
FL_ANALYZER_API bool __cdecl FlAnalyzerView(analyzer::ViewSnapshot*,uint32_t);
}
