#pragma once
#include "performance_analyzer.h"
namespace analyzer {
enum class MemoryOwner : uint32_t { Rp11Cpu, ReadFile, Ximage, Count };
constexpr unsigned MemoryOwners=3, AllocationSamples=128, AllocationStackDepth=8;
struct MemoryTotals {uint64_t liveBytes=0,liveCount=0,allocations=0,frees=0,allocatedBytes=0,freedBytes=0;};
struct AllocationSample {
    uint64_t address=0,bytes=0,generation=0,epoch=0,stack[AllocationStackDepth]{};
    uint32_t owner=0,depth=0;
};
struct MemoryPoint {uint64_t qpc=0,privateCommit=0,workingSet=0,ownerBytes[MemoryOwners]{},gpuEstimate=0,dxgiUsage=0,validity=0;};
struct MemorySnapshot {
    uint32_t version=1,bytes=sizeof(MemorySnapshot);
    MemoryTotals owners[MemoryOwners]{},baseline[MemoryOwners]{};
    uint64_t epoch=0,qpc=0,privateCommit=0,workingSet=0,processValid=0;
    uint64_t dropped=0,unknownFrees=0,tableLive=0,sampleCount=0,tableBytes=0;
    uint64_t sampleEvery=16,stackEnabled=0,baselineUnknown=0;
    uint64_t historyCount=0,processCpuValid=0,processCpuPartsPerMillion=0,stackUnwindFailures=0;
    MemoryPoint history[256]{};
    AllocationSample samples[AllocationSamples]{};
};
}
extern "C" {
FL_ANALYZER_API void __cdecl FlAnalyzerAllocation(uint32_t owner,const void* before,uint64_t oldBytes,const void* after,uint64_t newBytes);
FL_ANALYZER_API bool __cdecl FlAnalyzerMemorySnapshot(analyzer::MemorySnapshot*,uint32_t);
FL_ANALYZER_API bool __cdecl FlAnalyzerAllocationStacks(bool enabled,uint32_t sampleEvery);
}
namespace analyzer {
inline void AllocationChange(MemoryOwner owner,const void* before,uint64_t oldBytes,const void* after,uint64_t newBytes){
#if defined(FL_ANALYZER_ENABLED)
    FlAnalyzerAllocation(static_cast<uint32_t>(owner),before,oldBytes,after,newBytes);
#else
    (void)owner;(void)before;(void)oldBytes;(void)after;(void)newBytes;
#endif
}
// Explicit source owner, not a CRT replacement. Allocation behavior is unchanged.
class AllocationOwner {
    MemoryOwner owner;const void* address=nullptr;uint64_t size=0;
public:
    explicit AllocationOwner(MemoryOwner o):owner(o){}
    AllocationOwner(const AllocationOwner&)=delete;
    AllocationOwner& operator=(const AllocationOwner&)=delete;
    ~AllocationOwner(){Reset();}
    void Reset(const void* p=nullptr,uint64_t bytes=0){
#if defined(FL_ANALYZER_ENABLED)
        FlAnalyzerAllocation(static_cast<uint32_t>(owner),address,size,p,bytes);
#endif
        address=p;size=p?bytes:0;
    }
};
}
