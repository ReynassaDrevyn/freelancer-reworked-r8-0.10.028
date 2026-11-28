#pragma once
#include <stdint.h>

// DACOM owns the only service. Stable numeric IDs: append, never reorder.
namespace analyzer {
enum class Id : uint32_t {
#define ANALYZER_ID(n) n,
#include "analyzer_registry.inc"
#undef ANALYZER_ID
    Count
};
enum class Mode : uint32_t { Off, Overview, Focused };
enum class State : uint32_t { Idle, Recording, Finalizing, Stopped, Armed };
enum : uint32_t { Span = 1, Counter = 2, GpuDuration = 3,
    Wait = 1, Loading = 2, Inactive = 4, GpuLate = 8, GpuCopy = 16,
    GpuScenePresent=32, GpuCompositionPresent=64, GpuOverlayPresent=128 };
constexpr uint32_t LegacyIdCount = static_cast<uint32_t>(Id::GpuSceneAndUi);
constexpr uint32_t GpuIdCount = 4;
static_assert(LegacyIdCount==51, "Preserve the v1 ID and snapshot contract");
constexpr uint32_t ExtraScopeStart = LegacyIdCount + GpuIdCount;
static_assert(static_cast<uint32_t>(Id::ShaderCompile) == ExtraScopeStart);
constexpr uint32_t WorldGpuStart = static_cast<uint32_t>(Id::GpuWorldResolve);
constexpr uint32_t LegacyWorldGpuCount = 5;
constexpr uint32_t WorldGpuCount = LegacyWorldGpuCount + 8;
constexpr Id WorldGpuId(uint32_t index) {
    if (index < LegacyWorldGpuCount)
        return static_cast<Id>(WorldGpuStart + index);
    if (index == WorldGpuCount - 1)
        return Id::GpuWorldAsteroids;
    index -= LegacyWorldGpuCount;
    return index < 3 ? static_cast<Id>(static_cast<uint32_t>(Id::GpuWorldSkyBake) + index) :
           static_cast<Id>(static_cast<uint32_t>(Id::GpuWorldNebulaDepth) + index - 3);
}
constexpr uint32_t MaxGpuQueryObjects = 8 * (7 + 2 * WorldGpuCount);
constexpr bool IsGpuDuration(uint32_t id) {
    return id == static_cast<uint32_t>(Id::GpuWorldAsteroids) ||
           (id >= LegacyIdCount && id < ExtraScopeStart) ||
           (id >= WorldGpuStart && id < WorldGpuStart + LegacyWorldGpuCount) ||
           (id >= static_cast<uint32_t>(Id::GpuWorldSkyBake) &&
            id <= static_cast<uint32_t>(Id::GpuWorldProbeBake)) ||
           (id >= static_cast<uint32_t>(Id::GpuWorldNebulaDepth) &&
            id <= static_cast<uint32_t>(Id::GpuWorldNebulaAdditional));
}
struct Event {
    uint64_t begin, end, self, serial, parent, frame, value, epoch;
    uint32_t id, thread, kind, flags;
};
static_assert(sizeof(Event)==80, "Analyzer file record v1/v2");
// Native token only; never serialized. Must end on its originating thread in LIFO order.
struct Token {
    Token* parentToken = nullptr;
    uint64_t begin=0, child=0, serial=0, parent=0, frame=0, epoch=0;
    uint32_t id=0, thread=0, flags=0, depth=0;
    bool active=false;
};
struct Totals { uint64_t calls, inclusive, self, value, maximum; };
struct Snapshot {
    uint32_t version, state, mode, scopes;
    uint64_t epoch, frequency, records, dropped, clipped, evicted, rejectedThreads;
    uint64_t memoryBytes, collectorTicks, exportFailures, pendingScopes;
    // Frozen v1 ABI. GPU totals are available only through SnapshotV2.
    Totals totals[LegacyIdCount];
};
struct CaptureContext {
    uint32_t version=2, mode=0;
    uint64_t epoch=0, frame=0;
};
// One render-thread producer; cumulative per capture epoch. These totals bypass
// the event ring so overflow cannot erase the explanation for missing samples.
struct GpuStatus {
    uint64_t epoch=0, generation=0, capability=0; // 0 unknown, 1 available, 2 unavailable
    uint64_t submitted=0, completed=0, pending=0, poolLost=0, late=0;
    uint64_t expired=0, disjoint=0, invalid=0, apiErrors=0, incomplete=0;
    uint64_t cancelled=0, allocationFailures=0, queryObjects=0, cpuBytes=0; // QueryRing only; driver storage reported separately
};
struct SnapshotV2 {
    uint32_t version, bytes;
    Snapshot cpu;
    Totals gpu[GpuIdCount]; // nanoseconds in value/maximum; no CPU inclusive/self
    GpuStatus renderer;
};
}
#if defined(FL_ANALYZER_IMPLEMENTATION)
#define FL_ANALYZER_API __declspec(dllexport)
#else
#define FL_ANALYZER_API __declspec(dllimport)
#endif
extern "C" {
FL_ANALYZER_API bool __cdecl FlAnalyzerInitialize(uint32_t version);
FL_ANALYZER_API void __cdecl FlAnalyzerShutdown();
FL_ANALYZER_API bool __cdecl FlAnalyzerStart(uint32_t mode, uint32_t seconds);
FL_ANALYZER_API void __cdecl FlAnalyzerStop();
FL_ANALYZER_API void __cdecl FlAnalyzerBegin(analyzer::Token*, uint32_t id, uint32_t flags);
FL_ANALYZER_API void __cdecl FlAnalyzerEnd(analyzer::Token*);
FL_ANALYZER_API void __cdecl FlAnalyzerCount(uint32_t id, uint64_t value);
FL_ANALYZER_API bool __cdecl FlAnalyzerSnapshot(analyzer::Snapshot*, uint32_t bytes);
FL_ANALYZER_API bool __cdecl FlAnalyzerExport();
// Bounded atomic read; false means Off or a concurrent capture transition.
FL_ANALYZER_API bool __cdecl FlAnalyzerCaptureContext(analyzer::CaptureContext*, uint32_t bytes);
FL_ANALYZER_API bool __cdecl FlAnalyzerGpuDuration(const analyzer::CaptureContext*,
    uint64_t rendererGeneration, uint32_t id, uint64_t nanoseconds, uint32_t flags);
FL_ANALYZER_API bool __cdecl FlAnalyzerGpuStatus(const analyzer::GpuStatus*, uint32_t bytes);
FL_ANALYZER_API bool __cdecl FlAnalyzerSnapshotV2(analyzer::SnapshotV2*, uint32_t bytes);
}
namespace analyzer {
#if defined(FL_ANALYZER_ENABLED) || defined(FL_ANALYZER_IMPLEMENTATION)
class Scope {
    Token token;
public:
    explicit Scope(Id id, uint32_t flags=0) { FlAnalyzerBegin(&token,static_cast<uint32_t>(id),flags); }
    ~Scope() { Stop(); }
    void Stop() { FlAnalyzerEnd(&token); }
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
};
inline void Count(Id id,uint64_t value=1) { FlAnalyzerCount(static_cast<uint32_t>(id),value); }
#else
class Scope { public: explicit Scope(Id,uint32_t=0) {} void Stop() {} };
inline void Count(Id,uint64_t=1) {}
#endif
}
