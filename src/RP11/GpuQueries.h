#pragma once
#include "performance_analyzer.h"
#include <array>
#include <cstdint>

namespace rp11::gpu {
constexpr unsigned Slots=8, QueriesPerSlot=7+2*analyzer::WorldGpuCount,
                   QueryLimit=Slots*QueriesPerSlot, PollLimit=QueryLimit;
static_assert(QueryLimit == analyzer::MaxGpuQueryObjects);
enum class Read { Pending, Ready, Error };
enum class Pass : unsigned { SceneAndUi, Composition, Overlay };
enum class WorldPass : unsigned { Resolve, Reduce, Exposure, ToneMap, Hud, SkyBake, SunShadows, ProbeBake,
                                  NebulaDepth, NebulaMarch, NebulaComposite, NebulaAdditional, Asteroids };
// Backend calls are render-thread-only. Implementations must never flush/wait.
struct Driver {
    virtual ~Driver() = default;
    virtual bool Create(unsigned index, bool disjoint) = 0;
    virtual void ReleaseAll() = 0;
    virtual void Begin(unsigned index) = 0;
    virtual void End(unsigned index) = 0;
    virtual Read Get(unsigned index, bool disjoint, uint64_t& value, bool& invalid) = 0;
};
struct Sink {
    virtual ~Sink() = default;
    virtual bool Active(const analyzer::CaptureContext&) = 0;
    virtual void Duration(const analyzer::CaptureContext&, uint64_t generation,
                          analyzer::Id, uint64_t nanoseconds, uint32_t flags) = 0;
    virtual void Status(const analyzer::GpuStatus&) = 0;
};

class QueryRing {
public:
    QueryRing(Driver& driver, Sink& sink, const analyzer::GpuStatus& previous={})
        : driver(driver), sink(sink), status(previous) {}
    ~QueryRing();
    QueryRing(const QueryRing&)=delete;
    QueryRing& operator=(const QueryRing&)=delete;
    bool BeginFrame(const analyzer::CaptureContext&, uint64_t generation);
    void BeginPass(Pass);
    void EndPass(Pass, bool copy=false);
    void BeginWorldPass(WorldPass);
    void EndWorldPass(WorldPass);
    // Discard a non-presented sample while retaining the query pool and other frames.
    void EndFrame(bool discard = false);
    // Call on Off, reset, resize or shutdown BEFORE replacing the device/context.
    // Cancels pending work without issuing even an End query.
    void Cancel();
    const analyzer::GpuStatus& Status() const { return status; }
private:
    enum class State { Free, Recording, Pending, Quarantined };
    struct Slot {
        State state=State::Free;
        analyzer::CaptureContext capture{};
        uint64_t sequence=0, frequency=0;
        std::array<uint64_t,QueriesPerSlot-1> stamps{};
        unsigned issued=0, open=0, worldOpen=0;
        uint64_t read=0;
        bool invalid=false, expired=false, copy=false, incomplete=false, discarded=false;
    };
    Driver& driver;
    Sink& sink;
    std::array<Slot,Slots> slots{};
    analyzer::GpuStatus status{};
    analyzer::GpuStatus published{};
    uint64_t sequence=0;
    unsigned cursor=0;
    int active=-1;
    bool allocated=false, failed=false;
    void Report();
    void Poll(const analyzer::CaptureContext&);
    void Complete(Slot&);
    bool Active();
};
} // namespace rp11::gpu
