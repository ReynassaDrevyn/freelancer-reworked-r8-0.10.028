#include "GpuQueries.h"
#include <algorithm>
#include <limits>
#include <cstring>

namespace rp11::gpu {
QueryRing::~QueryRing() { Cancel(); }
void QueryRing::Report() {
    status.pending=0;
    for(const auto& slot:slots) if(slot.state!=State::Free) ++status.pending;
    status.queryObjects=allocated?QueryLimit:0;
    status.cpuBytes=sizeof(*this);
    if(status.epoch && std::memcmp(&status,&published,sizeof(status))!=0) {
        sink.Status(status);published=status;
    }
}
void QueryRing::Cancel() {
    if(!allocated && active<0 && status.pending==0 && !failed)return;
    for(auto& slot:slots) {
        if(slot.state!=State::Free && !slot.discarded) ++status.cancelled;
        slot={};
    }
    active=-1;
    if(allocated) driver.ReleaseAll();
    allocated=false;failed=false;
    Report();
}
bool QueryRing::BeginFrame(const analyzer::CaptureContext& capture, uint64_t gen) {
#if !defined(FL_ANALYZER_ENABLED)
    (void)capture;(void)gen;
    return false;
#else
    if(capture.version!=2 || capture.mode<1 || capture.mode>2 || !capture.epoch || !sink.Active(capture)) {
        Cancel();return false;
    }
    if(capture.epoch!=status.epoch || gen!=status.generation) {
        Cancel();
        if(capture.epoch!=status.epoch) status={};
        status.epoch=capture.epoch;status.generation=gen;
        sequence=0;cursor=0;
    }
    if(active>=0) { slots[active].invalid=true;slots[active].incomplete=true;EndFrame(); }
    ++sequence;
    if(failed) { ++status.poolLost;Report();return false; }
    if(!allocated) {
        for(unsigned q=0;q<QueryLimit;++q) {
            if(!driver.Create(q,q%QueriesPerSlot==0)) {
                driver.ReleaseAll();failed=true;++status.allocationFailures;
                status.capability=2;Report();return false;
            }
        }
        allocated=true;status.capability=1;
    }
    Poll(capture);
    if(!allocated || !sink.Active(capture)) { Cancel();return false; }
    for(unsigned i=0;i<Slots;++i) if(slots[i].state==State::Free) {
        auto& s=slots[i];s={};s.state=State::Recording;s.capture=capture;s.sequence=sequence;
        active=static_cast<int>(i);++status.submitted;
        driver.Begin(i*QueriesPerSlot);Report();return true;
    }
    ++status.poolLost;Report();return false;
#endif
}
bool QueryRing::Active() {
    if(active<0)return false;
    if(!sink.Active(slots[active].capture)) { Cancel();return false; }
    return true;
}
void QueryRing::BeginPass(Pass pass) {
    if(!Active())return;
    const unsigned p=static_cast<unsigned>(pass);
    auto& s=slots[active];
    // Coarse passes must be non-overlapping and chronological.
    if(p>=3 || s.open || (s.issued & (3u<<(2*p))) || ((s.issued&63u)>>(2*p))) {
        s.invalid=true;return;
    }
    const unsigned bit=2*p;
    driver.End(active*QueriesPerSlot+1+bit);
    s.issued|=1u<<bit;s.open=1u<<p;
}
void QueryRing::EndPass(Pass pass, bool copy) {
    if(!Active())return;
    const unsigned p=static_cast<unsigned>(pass);
    auto& s=slots[active];
    if(p>=3 || s.worldOpen || s.open!=(1u<<p)) { s.invalid=true;return; }
    const unsigned bit=2*p+1;
    driver.End(active*QueriesPerSlot+1+bit);
    s.issued|=1u<<bit;s.open=0;
    if(p==1)s.copy=copy;
}
void QueryRing::BeginWorldPass(WorldPass pass) {
    if(!Active())return;
    auto& s=slots[active];
    const unsigned index=static_cast<unsigned>(pass);
    if(index>=analyzer::WorldGpuCount || s.worldOpen || s.open!=1u) {
        s.invalid=true;
        return;
    }
    const unsigned bit=6+2*index;
    if(s.issued & (3u<<bit)) { s.invalid=true;return; }
    driver.End(active*QueriesPerSlot+1+bit);
    s.issued|=1u<<bit;
    s.worldOpen=1u<<index;
}
void QueryRing::EndWorldPass(WorldPass pass) {
    if(!Active())return;
    auto& s=slots[active];
    const unsigned index=static_cast<unsigned>(pass);
    if(index>=analyzer::WorldGpuCount || s.worldOpen!=(1u<<index)) {
        s.invalid=true;
        return;
    }
    const unsigned bit=7+2*index;
    driver.End(active*QueriesPerSlot+1+bit);
    s.issued|=1u<<bit;
    s.worldOpen=0;
}
void QueryRing::EndFrame(bool discard) {
    if(!Active())return;
    auto& s=slots[active];
    if(discard) { s.discarded=true; ++status.cancelled; }
    else if(s.incomplete || s.open || !s.issued) { s.invalid=true;++status.incomplete; }
    driver.End(active*QueriesPerSlot);
    s.state=State::Pending;active=-1;Report();
}
void QueryRing::Complete(Slot& s) {
    if(s.discarded) { s={};return; }
    if(s.invalid || s.expired) { if(s.invalid)++status.invalid;s={};return; }
    uint64_t first=0,last=0;bool have=false;
    for(unsigned bit=0;bit<6;++bit) if(s.issued&(1u<<bit)) {
        if(have && s.stamps[bit]<last) { ++status.invalid;s={};return; }
        if(!have)first=s.stamps[bit];
        last=s.stamps[bit];have=true;
    }
    if(!s.frequency || !have) { ++status.invalid;s={};return; }
    // A long double is double on MSVC. Check before conversion; fractional ns
    // are rounded down and never interpreted as QPC ticks.
    auto ns=[&](uint64_t ticks, uint64_t& out) {
        long double value=static_cast<long double>(ticks)*1000000000.L/s.frequency;
        if(value>=static_cast<long double>(std::numeric_limits<uint64_t>::max()))return false;
        out=static_cast<uint64_t>(value);return true;
    };
    std::array<uint64_t,4> values{};
    if(!ns(last-first,values[3])) { ++status.invalid;s={};return; }
    for(unsigned p=0;p<3;++p) if((s.issued&(3u<<(2*p)))==(3u<<(2*p))) {
        if(!ns(s.stamps[2*p+1]-s.stamps[2*p],values[p])) { ++status.invalid;s={};return; }
    }
    std::array<uint64_t,analyzer::WorldGpuCount> worldValues{};
    for(unsigned p=0;p<analyzer::WorldGpuCount;++p) {
        const unsigned bit=6+2*p;
        if(!(s.issued&(1u<<bit)))continue;
        const uint64_t begin=s.stamps[bit],end=s.stamps[bit+1];
        if(begin<s.stamps[0] || end<begin || end>s.stamps[1] ||
           !ns(end-begin,worldValues[p])) { ++status.invalid;s={};return; }
    }
    uint32_t flags=sequence-s.sequence>8?analyzer::GpuLate:0;
    if(flags)++status.late;
    for(unsigned p=0;p<3;++p) if((s.issued&(3u<<(2*p)))==(3u<<(2*p)))
        sink.Duration(s.capture,status.generation,static_cast<analyzer::Id>(analyzer::LegacyIdCount+p),
                      values[p],flags|((p==1 && s.copy)?analyzer::GpuCopy:0));
    for(unsigned p=0;p<analyzer::WorldGpuCount;++p) if(s.issued&(1u<<(6+2*p)))
        sink.Duration(s.capture,status.generation,
                      analyzer::WorldGpuId(p),worldValues[p],flags);
    unsigned presence=0;
    for(unsigned p=0;p<3;++p) if((s.issued&(3u<<(2*p)))==(3u<<(2*p)))presence|=32u<<p;
    sink.Duration(s.capture,status.generation,analyzer::Id::GpuSubmissionEnvelope,values[3],flags|presence);
    ++status.completed;s={};
}
void QueryRing::Poll(const analyzer::CaptureContext& capture) {
    if(!sink.Active(capture)) { Cancel();return; }
    unsigned calls=0;
    for(unsigned visited=0;visited<Slots && calls<PollLimit;++visited) {
        unsigned i=cursor;cursor=(cursor+1)%Slots;
        auto& s=slots[i];
        if(s.state!=State::Pending || sequence-s.sequence<2)continue;
        if(sequence-s.sequence>=120 && !s.expired) { s.expired=true;++status.expired; }
        // Read disjoint plus each issued timestamp at most once per boundary.
        // A discarded sample only waits for its enclosing disjoint query.
        const uint64_t wanted=s.discarded?1u:1u|(uint64_t{s.issued}<<1);
        for(unsigned q=0;q<QueriesPerSlot && calls<PollLimit;++q) {
            const uint64_t bit=uint64_t{1}<<q;
            if(!(wanted&bit) || (s.read&bit))continue;
            uint64_t value=0;bool invalid=false;++calls;
            auto result=driver.Get(i*QueriesPerSlot+q,q==0,value,invalid);
            if(result==Read::Pending)continue;
            if(result==Read::Error) {
                ++status.apiErrors;s.state=State::Quarantined;break;
            }
            s.read|=bit;
            if(q==0) { s.frequency=value;if(invalid && !s.discarded) { s.invalid=true;++status.disjoint; } }
            else s.stamps[q-1]=value;
        }
        if(s.state==State::Pending && (s.read&wanted)==wanted)Complete(s);
    }
}
} // namespace rp11::gpu
