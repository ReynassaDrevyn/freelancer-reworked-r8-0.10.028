#pragma once
#include "performance_analyzer.h"
namespace analyzer {
// Frozen separately from Snapshot/V2. All values are cumulative owner counts.
struct RenderTotals {
    uint64_t draws=0, primitives=0, uploadBytes=0, compiles=0;
    uint64_t cacheHits=0, cacheMisses=0, cacheRejected=0;
    uint64_t created=0, released=0, live=0, estimatedBytes=0;
};
struct RendererDetail {
    uint64_t epoch=0, generation=0, frame=0, qpc=0;
    RenderTotals totals{}, baseline{};
    uint64_t budgetQpc=0, localStatus=0, nonlocalStatus=0;
    uint64_t localUsage=0, localBudget=0, nonlocalUsage=0, nonlocalBudget=0;
    uint64_t adapterLuid=0, width=0, height=0;
};
// Status: 0 unknown, 1 valid, 2 unsupported, 3 API failure. Zero is not absence.
struct DetailSnapshot {
    uint32_t version=3, bytes=sizeof(DetailSnapshot);
    SnapshotV2 base{};
    RendererDetail renderer{};
};
}
extern "C" {
FL_ANALYZER_API bool __cdecl FlAnalyzerRendererDetail(const analyzer::RendererDetail*,uint32_t);
FL_ANALYZER_API bool __cdecl FlAnalyzerDetailSnapshot(analyzer::DetailSnapshot*,uint32_t);
}
