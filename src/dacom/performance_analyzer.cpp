#define FL_ANALYZER_IMPLEMENTATION
#define NOMINMAX
#include "performance_analyzer.h"
#include "analyzer_detail.h"
#include "analyzer_memory.h"
#include "analyzer_view.h"
#include "analyzer_playtest.h"
#include <memory>
#include <windows.h>
#include <psapi.h>
#include <intrin.h>
#pragma comment(lib,"psapi.lib")
#include <windows.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <cstdio>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <cstring>
#include <cmath>
#include <iterator>

namespace {
using namespace analyzer;
constexpr uint32_t Threads=64, Ring=512, History=65536, Depth=64;
constexpr uint32_t Ids=static_cast<uint32_t>(Id::Count);
const char* Names[]={
#define ANALYZER_ID(n) #n,
#include "analyzer_registry.inc"
#undef ANALYZER_ID
};
struct Slot {
    std::atomic<uint32_t> owner{0}; // 0 free, 1 owned, 2 retired (consumer recycles)
    std::atomic<uint32_t> write{0}, read{0};
    Event events[Ring];
};
Slot slots[Threads];
std::atomic<uint64_t> config{0}, dropped{0}, clipped{0}, rejected{0}, pending{0};
std::atomic<uint32_t> generation{0};
std::atomic<uint64_t> frame{0};
static_assert(std::atomic<uint64_t>::is_always_lock_free, "Analyzer hot-path atomics must not lock");
constexpr unsigned GpuWords=sizeof(GpuStatus)/sizeof(uint64_t);
static_assert(sizeof(GpuStatus)==17*sizeof(uint64_t), "GPU mailbox contract");
std::atomic<uint64_t> gpuWords[GpuWords]{};
std::atomic<uint64_t> gpuSequence{0};
std::atomic_flag gpuWriter=ATOMIC_FLAG_INIT;
GpuStatus ReadGpuStatus(uint64_t epoch) {
    GpuStatus result{};uint64_t words[GpuWords]{};
    auto before=gpuSequence.load(std::memory_order_seq_cst);
    if(before&1)return result;
    for(unsigned i=0;i<GpuWords;++i)words[i]=gpuWords[i].load(std::memory_order_seq_cst);
    if(before!=gpuSequence.load(std::memory_order_seq_cst))return result;
    memcpy(&result,words,sizeof(result));
    if(result.epoch!=epoch)return {};
    return result;
}
constexpr unsigned RenderWords=sizeof(RendererDetail)/sizeof(uint64_t);
std::atomic<uint64_t> renderWords[RenderWords]{},renderSequence{0};
std::atomic_flag renderWriter=ATOMIC_FLAG_INIT;
RendererDetail ReadRenderer(uint64_t epoch){
    RendererDetail result{};uint64_t words[RenderWords]{};
    const auto before=renderSequence.load();if(before&1)return result;
    for(unsigned i=0;i<RenderWords;++i)words[i]=renderWords[i].load();
    if(before!=renderSequence.load())return result;
    memcpy(&result,words,sizeof(result));return result.epoch==epoch?result:RendererDetail{};
}
struct Local {
    int slot=-1;
    uint32_t generation=0, sequence=0;
    Token* top=nullptr;
    ~Local() { if(slot>=0)slots[slot].owner.store(2,std::memory_order_release); }
};
thread_local Local local;
uint64_t Now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
#include "analyzer_memory.inc"
std::string Escape(const std::string& in);
#include "analyzer_playtest.inc"
struct Service {
    std::mutex mutex;
    std::thread worker;
    std::atomic<bool> quit{false};
    HANDLE wake=nullptr;
    bool initialized=false;
    Snapshot snapshot{};
    Totals extraTotals[Ids - ExtraScopeStart]{};
    Totals gpuTotals[GpuIdCount]{};
    GpuStatus gpuStatus{};
    RendererDetail renderer{};
    Request requests[16]{};unsigned requestRead=0,requestWrite=0;
    uint64_t controlSerial=0,lastAction=0,lastSuccess=0,requestDrops=0;
    uint64_t triggerQpc=0,thresholdMs=50;
    bool armed=false;
    char scene[128]{},settings[128]{};
    Bookmark bookmarks[Bookmarks]{};uint64_t bookmarkCount=0,bookmarkDrops=0;
    Event history[History];
    uint64_t count=0, epoch=0, deadline=0, utc=0, start=0;
    uint32_t exportSlot=0;
    std::wstring directory;
    PlaytestCollector playtest;
    uint64_t nextCheckpoint = 0;
    bool automatic = false;
};
Service& Get() { static Service service; return service; }
int ThreadSlot() {
    if(local.slot>=0)return local.slot;
    for(uint32_t i=0;i<Threads;++i) {
        uint32_t expected=0;
        if(slots[i].owner.compare_exchange_strong(expected,1,std::memory_order_acq_rel)) {
            local.slot=static_cast<int>(i);local.generation=++generation;local.sequence=0;return local.slot;
        }
    }
    ++rejected;return -1;
}
bool Emit(const Event& e) {
    int index=ThreadSlot();if(index<0){++dropped;return false;}
    Slot& s=slots[index];uint32_t w=s.write.load(std::memory_order_relaxed);
    if(w-s.read.load(std::memory_order_acquire)>=Ring){++dropped;return false;}
    s.events[w%Ring]=e;s.write.store(w+1,std::memory_order_release);
    // Ordinary flight can fill a 512-event ring inside the worker's 100 ms
    // polling interval. Wake in bounded batches, without blocking a producer.
    if ((w+1)%128==0) SetEvent(Get().wake);
    return true;
}
void Drain(Service& s) {
    for(auto& slot:slots) {
        uint32_t rd=slot.read.load(std::memory_order_relaxed),wr=slot.write.load(std::memory_order_acquire);
        while(rd!=wr) {
            const Event& e=slot.events[rd%Ring];
            if(e.epoch==s.epoch && e.id<Ids) {
                auto& t=e.id >= ExtraScopeStart ? s.extraTotals[e.id-ExtraScopeStart] : e.kind==GpuDuration?s.gpuTotals[e.id-LegacyIdCount]:s.snapshot.totals[e.id];
                if(e.kind==Span) { ++t.calls;t.inclusive+=e.end-e.begin;t.self+=e.self;t.maximum=std::max(t.maximum,e.end-e.begin); }
                else { ++t.calls;t.value+=e.value;t.maximum=std::max(t.maximum,e.value); }
                s.history[s.count%History]=e;++s.count;
                if(s.armed && e.id==static_cast<uint32_t>(Id::Frame) && e.kind==Span && !(e.flags&(Loading|Inactive)) && (e.end-e.begin)*1000/s.snapshot.frequency>=s.thresholdMs){
                    s.armed=false;s.triggerQpc=e.end;s.deadline=e.end+5*s.snapshot.frequency;s.snapshot.state=static_cast<uint32_t>(State::Recording);
                }
            }
            ++rd;
        }
        slot.read.store(rd,std::memory_order_release);
        if(slot.owner.load(std::memory_order_acquire)==2 && rd==slot.write.load(std::memory_order_acquire))
            slot.owner.store(0,std::memory_order_release);
    }
    auto gpu=ReadGpuStatus(s.epoch);if(gpu.epoch)s.gpuStatus=gpu;
    auto renderer=ReadRenderer(s.epoch);if(renderer.epoch)s.renderer=renderer;
    s.snapshot.records=s.count;s.snapshot.evicted=s.count>History?s.count-History:0;
    s.snapshot.dropped=dropped.load();s.snapshot.clipped=clipped.load();
    s.snapshot.rejectedThreads=rejected.load();s.snapshot.pendingScopes=pending.load();
}
std::string Escape(const std::string& in) {
    std::string out;for(unsigned char c:in) {
        if(c=='"'||c=='\\'){out+='\\';out+=c;}
        else if(c<32||c>126)out+='?';else out+=c;
    }return out;
}
const char* Unit(uint32_t id) {
    if(IsGpuDuration(id))return "nanoseconds";
    switch(static_cast<Id>(id)) {
    case Id::FileReadBytes: case Id::FileReadRequestedBytes:
    case Id::PlaytestSkyBytes: case Id::PlaytestSunShadowBytes: case Id::PlaytestProbeBytes:
    case Id::PlaytestNebulaBytes: case Id::PlaytestAtmosphereBytes: return "bytes";
    case Id::PlaytestCombatLights: case Id::PlaytestTransitLights: return "items";
    case Id::SimulationDeltaUs: return "microseconds";
    case Id::QueueDepth: return "queued_items";
    case Id::Candidates: case Id::Matches: case Id::CacheHit: case Id::CacheMiss:
    case Id::FixtureCandidates: case Id::FixtureMatches: case Id::PlaytestDraws: return "items";
    case Id::PlaytestFrameState: return "packed_flags";
    default: return "qpc_ticks";
    }
}
// PE/RSDS identities describe the exact loaded image and matching PDB, without
// hashing files or copying machine-specific PDB paths on the producer hot path.
void Identity(FILE* f, HMODULE module) {
    if(!module){fprintf(f,"null");return;}
    const auto base=reinterpret_cast<const unsigned char*>(module);
    const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    const auto size=nt->OptionalHeader.SizeOfImage;
    fprintf(f,"{\"timestamp\":%lu,\"image_size\":%lu,\"machine\":%u,\"pdb\":",nt->FileHeader.TimeDateStamp,size,nt->FileHeader.Machine);
    bool found=false;
    const auto& directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if(directory.VirtualAddress<=size && directory.Size<=size-directory.VirtualAddress) {
        const auto entries=reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(base+directory.VirtualAddress);
        for(unsigned i=0;i<directory.Size/sizeof(IMAGE_DEBUG_DIRECTORY);++i) {
            const auto& d=entries[i];
            if(d.Type!=IMAGE_DEBUG_TYPE_CODEVIEW || d.SizeOfData<24 || d.AddressOfRawData>size || d.SizeOfData>size-d.AddressOfRawData)continue;
            const auto cv=base+d.AddressOfRawData;if(memcmp(cv,"RSDS",4))continue;
            uint32_t age;memcpy(&age,cv+20,4);
            fprintf(f,"{\"rsds_guid_bytes\":\"");for(unsigned j=4;j<20;++j)fprintf(f,"%02x",cv[j]);
            fprintf(f,"\",\"age\":%u}",age);found=true;break;
        }
    }
    if(!found)fprintf(f,"null");fprintf(f,"}");
}
void ExportMemory(FILE* f){
    MemorySnapshot m;MemoryLock();m=memory.snapshot;MemoryUnlock();
    fprintf(f,"\"memory\":{\"epoch\":%llu,\"qpc\":%llu,\"private_commit\":%llu,\"working_set\":%llu,\"process_valid\":%llu,\"dropped\":%llu,\"unknown_frees\":%llu,\"table_live\":%llu,\"table_bytes\":%llu,\"sample_every\":%llu,\"stack_enabled\":%llu,\"owners\":[",m.epoch,m.qpc,m.privateCommit,m.workingSet,m.processValid,m.dropped,m.unknownFrees,m.tableLive,m.tableBytes,m.sampleEvery,m.stackEnabled);
    for(unsigned i=0;i<MemoryOwners;++i){auto& t=m.owners[i];auto& b=m.baseline[i];
        fprintf(f,"%s{\"owner\":%u,\"live_bytes\":%llu,\"live_count\":%llu,\"allocations\":%llu,\"frees\":%llu,\"allocated_bytes\":%llu,\"freed_bytes\":%llu,\"baseline_bytes\":%llu,\"baseline_count\":%llu}",i?",":"",i,t.liveBytes,t.liveCount,t.allocations,t.frees,t.allocatedBytes,t.freedBytes,b.liveBytes,b.liveCount);
    }
    fprintf(f,"],\"stack_unwind_failures\":%llu,",m.stackUnwindFailures);
    fprintf(f,"\"history_count\":%llu,\"history_evicted\":%llu,\"process_cpu_valid\":%llu,\"process_cpu_parts_per_million_of_one_core\":%llu,\"history\":[",m.historyCount,m.historyCount>256?m.historyCount-256:0,m.processCpuValid,m.processCpuPartsPerMillion);
    uint64_t first=m.historyCount>256?m.historyCount-256:0;
    for(uint64_t i=first;i<m.historyCount;++i){auto& h=m.history[i%256];fprintf(f,"%s{\"qpc\":%llu,\"private_commit\":%llu,\"working_set\":%llu,\"owner_bytes\":[%llu,%llu,%llu],\"gpu_estimate\":%llu,\"dxgi_local_usage\":%llu,\"validity_mask\":%llu}",i==first?"":",",h.qpc,h.privateCommit,h.workingSet,h.ownerBytes[0],h.ownerBytes[1],h.ownerBytes[2],h.gpuEstimate,h.dxgiUsage,h.validity);}
    fprintf(f,"],\"samples\":[");
    for(unsigned i=0;i<m.sampleCount;++i){auto& row=m.samples[i];
        fprintf(f,"%s{\"address\":%llu,\"bytes\":%llu,\"generation\":%llu,\"epoch\":%llu,\"owner\":%u,\"stack\":[",i?",":"",row.address,row.bytes,row.generation,row.epoch,row.owner);
        for(unsigned j=0;j<row.depth;++j){
            HMODULE module=nullptr;wchar_t path[2048]{};
            bool ok=GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(uintptr_t(row.stack[j])),&module)!=0;
            fprintf(f,"%s{\"pc\":%llu,\"module_base\":%llu,\"identity\":",j?",":"",row.stack[j],uint64_t(reinterpret_cast<uintptr_t>(module)));
            DWORD pathLength=0;if(ok){Identity(f,module);pathLength=GetModuleFileNameW(module,path,2048);}else fprintf(f,"null");
            char utf8[8192]{};WideCharToMultiByte(CP_UTF8,0,path,-1,utf8,sizeof(utf8),nullptr,nullptr);
            auto escaped=Escape(utf8);bool omitted=pathLength>=2048 || escaped.size()>1024;
            if(omitted)escaped.clear(); // 1024 frames x <=1024 escaped path bytes keeps metadata below 2 MiB
            fprintf(f,",\"module\":\"%s\",\"module_path_omitted\":%s}",escaped.c_str(),omitted?"true":"false");if(ok)FreeLibrary(module);
        }
        fprintf(f,"]}");
    }
    fprintf(f,"],\"coverage\":\"Owners: 0 RP11 CPU vertex/index storage, 1 ReadFile MEM owned/adopted buffers, 2 ximage conversion temporary. Other CRT/custom/OS paths uninstrumented. Baseline bytes have unknown allocation stacks. Live totals count logical owner payload/capacity, not total heap commit. Focused table 4096 entries, 32 probes, displayed/exported survivors capped at 128; stack sample stride explicit. Missing rows and unknown frees prevent exact survivor attribution. Optional CPU/OS sampler unavailable: no reliable nonintrusive adapter in this batch.\"},");
}
bool Export(Service& s) try {
    namespace fs=std::filesystem;
    // No arbitrary caller path: only the recorder's marked flat managed session.
    if(s.directory.empty())return false;
    fs::path dir(s.directory);
    DWORD attrs=GetFileAttributesW(dir.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    std::ifstream marker(dir/L"managed.txt");std::string tag;std::getline(marker,tag);
    if(tag!="Freelancer native diagnostics v1")return false;
    auto base=dir/(s.automatic ? (s.exportSlot ? L"analyzer-auto-1" : L"analyzer-auto-0") :
                                (s.exportSlot ? L"analyzer-1" : L"analyzer-0"));
    auto bin=base;bin+=L".bin";auto json=base;json+=L".json";
    for(const auto& p:{bin,json}) {
        DWORD a=GetFileAttributesW(p.c_str());if(a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    }
    FILE* f=nullptr;if(_wfopen_s(&f,bin.c_str(),L"wb"))return false;
    const char magic[8]={'F','L','P','A','0','0','0','2'};
    uint64_t first=s.count>History?s.count-History:0;
    const uint64_t cutoff=s.triggerQpc>10*s.snapshot.frequency?s.triggerQpc-10*s.snapshot.frequency:0;
    uint32_t retained=0;for(uint64_t i=first;i<s.count;++i)if(s.history[i%History].end>=cutoff)++retained;
    uint32_t header[4]={2,sizeof(Event),retained,0};
    uint64_t clock[2]={s.snapshot.frequency,s.epoch};
    bool ok=fwrite(magic,1,8,f)==8 && fwrite(header,sizeof(header),1,f)==1 && fwrite(clock,sizeof(clock),1,f)==1;
    for(uint64_t i=first;ok && i<s.count;++i)if(s.history[i%History].end>=cutoff)ok=fwrite(&s.history[i%History],sizeof(Event),1,f)==1;
    if(fclose(f))ok=false;
    if(!ok)return false;
    if(_wfopen_s(&f,json.c_str(),L"wb"))return false;
    char exe[MAX_PATH]={};GetModuleFileNameA(nullptr,exe,MAX_PATH);
    MEMORYSTATUSEX mem{};mem.dwLength=sizeof(mem);GlobalMemoryStatusEx(&mem);
    SYSTEM_INFO cpu{};GetNativeSystemInfo(&cpu);
    fprintf(f,"{\"schema\":2,\"record_bytes\":80,\"pointer_bits\":%u,\"process\":%lu,\"executable\":\"%s\",\"build\":\"%s %s\",\"module_provenance\":\"loaded PE and RSDS identities; full module hashes in external recorder\",",unsigned(sizeof(void*)*8),GetCurrentProcessId(),Escape(exe).c_str(),__DATE__,__TIME__);
    HMODULE serviceModule=nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&FlAnalyzerInitialize),&serviceModule);
    fprintf(f,"\"identities\":{\"executable\":");Identity(f,GetModuleHandleW(nullptr));
    fprintf(f,",\"service\":");Identity(f,serviceModule);
    fprintf(f,",\"renderer\":");Identity(f,GetModuleHandleW(L"RP11.dll"));
    fprintf(f,",\"readfile\":");Identity(f,GetModuleHandleW(L"ReadFile.dll"));
    fprintf(f,",\"ximage\":");Identity(f,GetModuleHandleW(L"ximage.dll"));fprintf(f,"},");
    fprintf(f,"\"frequency\":%llu,\"epoch\":%llu,\"qpc_start\":%llu,\"utc_100ns\":%llu,\"mode\":%u,\"state\":%u,\"cpu_count\":%lu,\"physical_memory\":%llu,",s.snapshot.frequency,s.epoch,s.start,s.utc,s.snapshot.mode,s.snapshot.state,cpu.dwNumberOfProcessors,mem.ullTotalPhys);
    fprintf(f,"\"renderer\":\"unknown\",\"settings\":\"unknown\",\"scene_save\":\"unknown\",\"gpu\":\"GPU durations: nanoseconds, correlated by original CPU frame; not placed on QPC timeline. RP8 unsupported. RP11 scene plus in-scene UI, composition and overlay; RP11-owned resource counters available; hardware acceptance pending\",\"allocation_stacks\":\"opt-in selected owners; see memory coverage\",\"os_sampling\":\"not collected\",\"sampling\":\"all instrumented events subject to reported loss\",\"time_domain\":\"CPU elapsed QPC, inclusive waits; overlapping threads are not additive\",");
    fprintf(f,"\"capture_labels\":{\"scene\":\"%s\",\"settings\":\"%s\",\"trigger_qpc\":%llu,\"requested_prehistory_seconds\":10,\"requested_post_seconds\":5,\"bookmark_drops\":%llu,\"bookmarks\":[",Escape(s.scene).c_str(),Escape(s.settings).c_str(),s.triggerQpc,s.bookmarkDrops);
    for(unsigned i=0;i<s.bookmarkCount;++i)fprintf(f,"%s{\"qpc\":%llu,\"frame\":%llu,\"text\":\"%s\"}",i?",":"",s.bookmarks[i].qpc,s.bookmarks[i].frame,Escape(s.bookmarks[i].text).c_str());
    fprintf(f,"]},");
    fprintf(f,"\"records\":%llu,\"retained\":%u,\"dropped\":%llu,\"clipped\":%llu,\"evicted\":%llu,\"rejected_threads\":%llu,\"pending_scopes\":%llu,\"memory_bytes\":%llu,\"collector_ticks\":%llu,\"export_failures\":%llu,\"thread_limit\":64,\"depth_limit\":64,\"export_slot_bytes\":12582912,\"scopes\":[",s.count,header[2],s.snapshot.dropped,s.snapshot.clipped,s.snapshot.evicted,s.snapshot.rejectedThreads,s.snapshot.pendingScopes,s.snapshot.memoryBytes,s.snapshot.collectorTicks,s.snapshot.exportFailures);
    for(uint32_t i=0;i<Ids;++i) {
        auto& t=i>=ExtraScopeStart ? s.extraTotals[i-ExtraScopeStart] : i<LegacyIdCount?s.snapshot.totals[i]:s.gpuTotals[i-LegacyIdCount];
        fprintf(f,"%s{\"id\":%u,\"name\":\"%s\",\"unit\":\"%s\",\"kind\":\"%s\",\"calls\":%llu,\"inclusive_ticks\":%llu,\"self_ticks\":%llu,\"value_sum\":%llu,\"maximum\":%llu}",i?",":"",i,Names[i],Unit(i),IsGpuDuration(i)?"gpu_duration":strcmp(Unit(i),"qpc_ticks")==0?"scope":"counter",t.calls,t.inclusive,t.self,t.value,t.maximum);
    }
    const auto& r=s.renderer;
    fprintf(f,"],");ExportMemory(f);
    fprintf(f,"\"renderer_detail\":{\"epoch\":%llu,\"generation\":%llu,\"frame\":%llu,\"qpc\":%llu,\"budget_qpc\":%llu,\"local_status\":%llu,\"nonlocal_status\":%llu,\"local_usage\":%llu,\"local_budget\":%llu,\"nonlocal_usage\":%llu,\"nonlocal_budget\":%llu,\"adapter_luid\":%llu,\"width\":%llu,\"height\":%llu,",r.epoch,r.generation,r.frame,r.qpc,r.budgetQpc,r.localStatus,r.nonlocalStatus,r.localUsage,r.localBudget,r.nonlocalUsage,r.nonlocalBudget,r.adapterLuid,r.width,r.height);
    auto totals=[&](const char* name,const RenderTotals& t){
        fprintf(f,"\"%s\":{\"draws\":%llu,\"primitives\":%llu,\"upload_bytes\":%llu,\"compiles\":%llu,\"cache_hits\":%llu,\"cache_misses\":%llu,\"cache_rejected\":%llu,\"created\":%llu,\"released\":%llu,\"live\":%llu,\"estimated_bytes\":%llu}",name,t.draws,t.primitives,t.uploadBytes,t.compiles,t.cacheHits,t.cacheMisses,t.cacheRejected,t.created,t.released,t.live,t.estimatedBytes);
    };
    totals("totals",r.totals);fprintf(f,",");totals("capture_baseline",r.baseline);
    fprintf(f,",\"coverage\":\"RP11-owned draws, payload uploads and resource references; excludes direct ImGui, context/swapchain overhead and driver internals. Query objects reported separately. Estimates are buffer/texture payloads, not residency. Compiles count D3DCompile calls, including failures. Cache hits combine memory/disk; status 0 unknown, 1 valid, 2 unsupported, 3 API failure. Totals minus baseline are capture deltas.\"},");
    auto& g=s.gpuStatus;
    fprintf(f,"\"gpu_status\":{\"epoch\":%llu,\"generation\":%llu,\"capability\":%llu,\"submitted\":%llu,\"completed\":%llu,\"pending\":%llu,\"pool_lost\":%llu,\"late\":%llu,\"expired\":%llu,\"disjoint\":%llu,\"invalid\":%llu,\"api_errors\":%llu,\"incomplete\":%llu,\"cancelled\":%llu,\"allocation_failures\":%llu,\"query_objects\":%llu,\"ring_cpu_bytes\":%llu},\"gpu_contract\":\"event begin/end are QPC receipt time; value is GPU nanoseconds; serial is renderer generation; parent is zero; envelope overlaps passes and must not be added to them; envelope flags 32/64/128 identify scene/composition/overlay presence; flags 8=late,16=composition copy; absent pass has no duration record; counters may overlap by reason; unknown capability is not zero GPU time\"}\n",
        g.epoch,g.generation,g.capability,g.submitted,g.completed,g.pending,g.poolLost,g.late,g.expired,g.disjoint,g.invalid,g.apiErrors,g.incomplete,g.cancelled,g.allocationFailures,g.queryObjects,g.cpuBytes);ok=ferror(f)==0;if(fclose(f))ok=false;
    if(ok)s.exportSlot^=1;return ok;
} catch(...) { return false; }
void StopLocked(Service& s) {
    if(!(config.load(std::memory_order_acquire)&3)){Drain(s);return;}
    s.armed=false;
    config.store(s.epoch<<2,std::memory_order_release);
    s.snapshot.state=static_cast<uint32_t>(State::Finalizing);
    Drain(s);
    // Any producer still inside a scope at this boundary is explicitly incomplete.
    MemoryStop();
    s.snapshot.state=static_cast<uint32_t>(State::Stopped);
}
bool StartLocked(Service& s,uint32_t mode,uint32_t seconds){
    if(!s.initialized || mode<1 || mode>2 || (config.load()&3))return false;
    if(!MemoryStart(s.epoch+1,mode==2))return false;
    config=0;Drain(s);++s.epoch;s.count=0;
    s.armed=false;s.triggerQpc=0;s.bookmarkCount=s.bookmarkDrops=0;
    auto freq=s.snapshot.frequency,bytes=s.snapshot.memoryBytes,fail=s.snapshot.exportFailures;
    std::fill(std::begin(s.extraTotals),std::end(s.extraTotals),Totals{});
    s.snapshot={};std::fill(std::begin(s.gpuTotals),std::end(s.gpuTotals),Totals{});s.gpuStatus={};s.renderer={};s.snapshot.frequency=freq;s.snapshot.memoryBytes=bytes;s.snapshot.exportFailures=fail;
    s.snapshot.version=1;s.snapshot.scopes=LegacyIdCount;s.snapshot.epoch=s.epoch;s.snapshot.mode=mode;
    s.snapshot.state=static_cast<uint32_t>(State::Recording);
    dropped=0;clipped=0;rejected=0;frame=0;
    FILETIME ft;GetSystemTimePreciseAsFileTime(&ft);s.utc=(uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
    s.start=Now();if(mode==2 && seconds==0)seconds=30;
    seconds=std::min(seconds,3600u);s.deadline=seconds?s.start+freq*seconds:0;
    config.store((s.epoch<<2)|mode,std::memory_order_release);SetEvent(s.wake);return true;
}
bool StartRequested(Service& s, uint32_t mode, uint32_t seconds) {
    if (s.automatic) {
        StopLocked(s);
        s.playtest.Consume(s.epoch, s.count, s.history);
        if (!Export(s)) ++s.snapshot.exportFailures;
        s.automatic = false;
    }
    return StartLocked(s, mode, seconds);
}
void ProcessRequests(Service& s){
    while(s.requestRead!=s.requestWrite){
        const auto request=s.requests[s.requestRead++%16];bool ok=false;
        switch(static_cast<Action>(request.action)){
        case Action::Overview:ok=StartRequested(s,1,request.seconds);break;
        case Action::Focused:ok=StartRequested(s,2,request.seconds);break;
        case Action::Stop:StopLocked(s);ok=true;break;
        case Action::Export:if(!(config.load()&3)){Drain(s);ok=Export(s);if(!ok)++s.snapshot.exportFailures;}break;
        case Action::Arm:ok=StartRequested(s,2,0);if(ok){s.armed=true;s.deadline=0;s.thresholdMs=std::clamp<uint64_t>(request.value,1,10000);s.snapshot.state=static_cast<uint32_t>(State::Armed);}break;
        case Action::Bookmark:if(config.load()&3){
            if(s.bookmarkCount<Bookmarks){auto& b=s.bookmarks[s.bookmarkCount++];b.qpc=Now();b.frame=frame.load();strncpy_s(b.text,request.text,_TRUNCATE);ok=true;}else ++s.bookmarkDrops;
        }break;
        case Action::Scene:case Action::Settings:if(!(config.load()&3)){
            auto target=request.action==static_cast<uint32_t>(Action::Scene)?s.scene:s.settings;
            strncpy_s(target,128,request.text,_TRUNCATE);ok=true;
        }break;
        case Action::Toggle:if(config.load()&3){StopLocked(s);ok=true;}else ok=StartLocked(s,1,0);break;
        case Action::Stacks:if(!(config.load()&3)){
            MemoryLock();memory.stacks=request.value!=0;memory.sampleEvery=std::clamp(request.seconds,1u,65536u);MemoryUnlock();ok=true;
        }break;
        }
        ++s.controlSerial;s.lastAction=request.action;s.lastSuccess=ok;
    }
}
void Worker() {
    Service& s=Get();
    while(!s.quit.load()) {
        WaitForSingleObject(s.wake,(config.load()&3)?100:INFINITE);
        std::lock_guard<std::mutex> lock(s.mutex);
        if(s.quit.load())break;
        ProcessRequests(s);
        uint64_t start=Now();if(config.load()&3)MemoryPoll(s.snapshot.frequency);Drain(s);s.snapshot.collectorTicks+=Now()-start;
        if (playtestQueue.enabled) s.playtest.Consume(s.epoch, s.count, s.history);
        if(s.deadline && Now()>=s.deadline && s.snapshot.state==static_cast<uint32_t>(State::Recording)) {
            StopLocked(s);if(!Export(s))++s.snapshot.exportFailures;
            if (playtestQueue.enabled && StartLocked(s, 1, 0)) s.automatic = true;
        }
        if (s.automatic && (config.load() & 3) && Now() >= s.nextCheckpoint) {
            s.nextCheckpoint = Now() + 120 * s.snapshot.frequency;
            if (!Export(s)) ++s.snapshot.exportFailures;
        }
    }
}
}
extern "C" bool __cdecl FlAnalyzerInitialize(uint32_t version) {
    if(version!=1 && version!=2)return false;
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);
    if(s.initialized)return true;
    LARGE_INTEGER f;QueryPerformanceFrequency(&f);s.snapshot.frequency=f.QuadPart;
    s.snapshot.version=1;s.snapshot.scopes=LegacyIdCount;s.snapshot.memoryBytes=sizeof(Service)+sizeof(slots)+sizeof(gpuWords)+sizeof(gpuSequence)+sizeof(gpuWriter)+sizeof(renderWords)+sizeof(renderSequence)+sizeof(renderWriter)+sizeof(memory);
    wchar_t dir[2048]={};DWORD n=GetEnvironmentVariableW(L"FL_PLAYTEST_DIR",dir,2048);
    s.directory.clear();if(n && n<2048)s.directory=dir;
    s.wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!s.wake)return false;
    s.requestRead=s.requestWrite=0;
    s.quit=false;s.initialized=true;s.worker=std::thread(Worker);return true;
}
extern "C" bool __cdecl FlAnalyzerStartPlaytest() {
    Service& s = Get();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.initialized || s.directory.empty() || playtestQueue.enabled || (config.load() & 3)) return false;
    const std::filesystem::path dir(s.directory);
    const DWORD attributes = GetFileAttributesW(dir.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    std::ifstream marker(dir / L"managed.txt");
    std::string tag;
    if (!std::getline(marker, tag) || tag != "Freelancer native diagnostics v1") return false;
    if (!s.playtest.Open(dir, s.snapshot.frequency)) return false;
    if (!StartLocked(s, 1, 0)) { s.playtest.Close(); return false; }
    s.automatic = true;
    s.nextCheckpoint = Now() + 120 * s.snapshot.frequency;
    playtestQueue.enabled.store(true, std::memory_order_release);
    return true;
}
extern "C" bool __cdecl FlAnalyzerPlaytestNote(const PlaytestNote* note, uint32_t bytes) {
    // All notes are produced on the client thread. Readers never acquire its lock.
    if (!note || !playtestQueue.enabled.load(std::memory_order_acquire)) return false;
    const bool cameraMarker = bytes == sizeof(PlaytestCameraMarker) && note->kind == PlaytestNoteKind::Marker;
    if (bytes != sizeof(*note) && !cameraMarker) return false;
    unsigned write = playtestQueue.write.load(std::memory_order_relaxed);
    if (write - playtestQueue.read.load(std::memory_order_acquire) >= PlaytestNoteCapacity) {
        ++playtestQueue.dropped;
        return false;
    }
    auto& entry = playtestQueue.items[write % PlaytestNoteCapacity];
    entry = {*note, Now(), frame.load(), config.load() >> 2};
    entry.note.text[sizeof(entry.note.text) - 1] = 0;
    if (cameraMarker) {
        entry.camera = reinterpret_cast<const PlaytestCameraMarker*>(note)->camera;
        entry.camera.systemNickname[sizeof(entry.camera.systemNickname) - 1] = 0;
    }
    playtestQueue.write.store(write + 1, std::memory_order_release);
    return true;
}
extern "C" bool __cdecl FlAnalyzerPlaytestDrawState(const FPlaytestDrawState* snapshot, uint32_t bytes) {
    if (!snapshot || bytes != sizeof(*snapshot) || !playtestQueue.enabled.load(std::memory_order_acquire))
        return false;
    const auto write = drawStateQueue.write.load(std::memory_order_relaxed);
    if (write - drawStateQueue.read.load(std::memory_order_acquire) >= DrawStateCapacity) {
        ++playtestQueue.dropped;
        return false;
    }
    auto& entry = drawStateQueue.items[write % DrawStateCapacity];
    entry.snapshot = *snapshot;
    entry.qpc = Now();
    entry.frame = frame.load();
    entry.epoch = config.load() >> 2;
    drawStateQueue.write.store(write + 1, std::memory_order_release);
    return true;
}
extern "C" void __cdecl FlAnalyzerShutdown() {
    Service& s=Get();
    { std::lock_guard<std::mutex> lock(s.mutex);if(!s.initialized)return;
      bool recording=(config.load()&3)!=0;StopLocked(s);if(recording && !Export(s))++s.snapshot.exportFailures;
      if (playtestQueue.enabled.exchange(false)) {
          s.playtest.Consume(s.epoch, s.count, s.history);
          s.playtest.Close();
          if (s.playtest.Failed()) OutputDebugStringA("PLAYTEST_CAPTURE_FAILURE: analyzer telemetry write failed");
      }
      s.quit=true;SetEvent(s.wake); }
    if(s.worker.joinable())s.worker.join();
    CloseHandle(s.wake);s.wake=nullptr;s.initialized=false;
}
extern "C" bool __cdecl FlAnalyzerStart(uint32_t mode,uint32_t seconds){
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);return StartLocked(s,mode,seconds);
}
extern "C" void __cdecl FlAnalyzerStop() {
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);if(s.initialized)StopLocked(s);
}
extern "C" void __cdecl FlAnalyzerBegin(Token* t,uint32_t id,uint32_t flags) {
    if(!t)return;t->active=false;
    uint64_t c=config.load(std::memory_order_acquire);if(!(c&3) || id>=Ids || IsGpuDuration(id))return;
    uint32_t depth=local.top?local.top->depth+1:0;if(depth>=Depth){++dropped;return;}
    if(ThreadSlot()<0){++dropped;return;}
    t->epoch=c>>2;t->id=id;t->flags=flags;t->depth=depth;t->thread=GetCurrentThreadId();
    t->parentToken=local.top;t->parent=(local.top && local.top->epoch==t->epoch)?local.top->serial:0;
    t->serial=(uint64_t(local.generation)<<32)|++local.sequence;t->child=0;
    t->frame=id==static_cast<uint32_t>(Id::Frame)?++frame:frame.load();
    t->begin=Now();t->active=true;local.top=t;++pending;
}
extern "C" void __cdecl FlAnalyzerEnd(Token* t) {
    if(!t || !t->active)return;
    if(t->thread!=GetCurrentThreadId()){++clipped;return;}
    if(local.top!=t) {
        for(Token* child=local.top;child;child=child->parentToken)if(child->parentToken==t) {
            child->parentToken=t->parentToken;child->parent=0;break;
        }
        t->active=false;--pending;++clipped;return;
    }
    t->active=false;local.top=t->parentToken;--pending;
    uint64_t c=config.load(std::memory_order_acquire);
    if(!(c&3) || (c>>2)!=t->epoch){++clipped;return;}
    uint64_t end=Now(),duration=end-t->begin;
    if(local.top && local.top->epoch==t->epoch)local.top->child+=duration;
    Event e{t->begin,end,duration-std::min(duration,t->child),t->serial,t->parent,t->frame,0,t->epoch,t->id,t->thread,Span,t->flags};Emit(e);
}
extern "C" void __cdecl FlAnalyzerCount(uint32_t id,uint64_t value) {
    uint64_t c=config.load(std::memory_order_acquire);if(!(c&3)||id>=Ids||IsGpuDuration(id))return;
    uint64_t now=Now();uint64_t parent=(local.top && local.top->epoch==(c>>2))?local.top->serial:0;
    Event e{now,now,0,0,parent,frame.load(),value,c>>2,id,GetCurrentThreadId(),Counter,0};Emit(e);
}
extern "C" bool __cdecl FlAnalyzerSnapshot(Snapshot* out,uint32_t bytes) {
    if(!out || bytes!=sizeof(Snapshot))return false;
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);if(!s.initialized)return false;Drain(s);*out=s.snapshot;return true;
}
extern "C" bool __cdecl FlAnalyzerExport() {
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);
    if(!s.initialized || (config.load()&3))return false;
    Drain(s);bool ok=Export(s);if(!ok)++s.snapshot.exportFailures;return ok;
}

extern "C" bool __cdecl FlAnalyzerCaptureContext(CaptureContext* out,uint32_t bytes) {
    if(!out || bytes!=sizeof(*out) || out->version!=2)return false;
    *out={};
    uint64_t c=config.load(std::memory_order_acquire);
    if(!(c&3))return false;
    auto f=frame.load(std::memory_order_acquire);
    if(c!=config.load(std::memory_order_acquire))return false;
    out->mode=static_cast<uint32_t>(c&3);out->epoch=c>>2;out->frame=f;return true;
}
extern "C" bool __cdecl FlAnalyzerGpuDuration(const CaptureContext* source,
    uint64_t rendererGeneration,uint32_t id,uint64_t ns,uint32_t flags) {
    if(!source || source->version!=2 || !IsGpuDuration(id) ||
       (flags&~(GpuLate|GpuCopy|GpuScenePresent|GpuCompositionPresent|GpuOverlayPresent)) ||
       ((flags&224) && id!=static_cast<uint32_t>(Id::GpuSubmissionEnvelope)) ||
       ((flags&GpuCopy) && id!=static_cast<uint32_t>(Id::GpuComposition)))return false;
    uint64_t c=config.load(std::memory_order_acquire);
    if(!(c&3) || (c>>2)!=source->epoch || source->mode!=(c&3))return false;
    uint64_t now=Now();
    Event e{now,now,0,rendererGeneration,0,source->frame,ns,source->epoch,id,GetCurrentThreadId(),GpuDuration,flags};
    return Emit(e);
}
extern "C" bool __cdecl FlAnalyzerGpuStatus(const GpuStatus* source,uint32_t bytes) {
    if(!source || bytes!=sizeof(*source) || !source->epoch || source->capability>2 || source->queryObjects>MaxGpuQueryObjects || source->pending>8)return false;
    // Same-epoch Off updates are accepted to expose cancellation without queries.
    if((config.load(std::memory_order_acquire)>>2)!=source->epoch)return false;
    if(gpuWriter.test_and_set(std::memory_order_acquire))return false;
    uint64_t words[GpuWords];memcpy(words,source,sizeof(words));
    gpuSequence.fetch_add(1,std::memory_order_seq_cst);
    for(unsigned i=0;i<GpuWords;++i)gpuWords[i].store(words[i],std::memory_order_seq_cst);
    gpuSequence.fetch_add(1,std::memory_order_seq_cst);
    gpuWriter.clear(std::memory_order_release);return true;
}
extern "C" bool __cdecl FlAnalyzerSnapshotV2(SnapshotV2* out,uint32_t bytes) {
    if(!out || bytes!=sizeof(*out) || out->version!=2)return false;
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);if(!s.initialized)return false;
    Drain(s);out->version=2;out->bytes=sizeof(*out);out->cpu=s.snapshot;
    std::copy(std::begin(s.gpuTotals),std::end(s.gpuTotals),std::begin(out->gpu));out->renderer=s.gpuStatus;return true;
}
extern "C" bool __cdecl FlAnalyzerRendererDetail(const RendererDetail* source,uint32_t bytes){
    if(!source || bytes!=sizeof(*source) || !source->epoch || source->localStatus>3 || source->nonlocalStatus>3)return false;
    const auto c=config.load();if(!(c&3) || (c>>2)!=source->epoch)return false;
    if(renderWriter.test_and_set())return false;
    uint64_t words[RenderWords];memcpy(words,source,sizeof(words));renderSequence.fetch_add(1);
    for(unsigned i=0;i<RenderWords;++i)renderWords[i].store(words[i]);
    renderSequence.fetch_add(1);renderWriter.clear();return true;
}
extern "C" bool __cdecl FlAnalyzerDetailSnapshot(DetailSnapshot* out,uint32_t bytes){
    if(!out || bytes!=sizeof(*out) || out->version!=3)return false;
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);if(!s.initialized)return false;
    Drain(s);*out={};out->base.version=2;out->base.bytes=sizeof(SnapshotV2);out->base.cpu=s.snapshot;
    std::copy(std::begin(s.gpuTotals),std::end(s.gpuTotals),std::begin(out->base.gpu));out->base.renderer=s.gpuStatus;
    out->renderer=s.renderer;return true;
}
extern "C" void __cdecl FlAnalyzerAllocation(uint32_t owner,const void* before,uint64_t oldBytes,const void* after,uint64_t newBytes){
    AllocationChange(owner,before,oldBytes,after,newBytes,_ReturnAddress());
}
extern "C" bool __cdecl FlAnalyzerMemorySnapshot(MemorySnapshot* out,uint32_t bytes){
    if(!out || bytes!=sizeof(*out) || out->version!=1)return false;
    if(memory.gate.test_and_set(std::memory_order_acquire))return false;
    if(config.load()&3){
        if(memory.table)MemoryRows();
        for(unsigned i=0;i<MemoryOwners;++i)memory.snapshot.owners[i]=memory.owners[i].Read();
        memory.snapshot.dropped=memory.dropped.load();
    }
    *out=memory.snapshot;MemoryUnlock();return true;
}
extern "C" bool __cdecl FlAnalyzerAllocationStacks(bool enabled,uint32_t sampleEvery){
    Service& s=Get();std::lock_guard<std::mutex> lock(s.mutex);
    if(config.load()&3 || !sampleEvery || sampleEvery>65536)return false;
    MemoryLock();memory.stacks=enabled;memory.sampleEvery=sampleEvery;MemoryUnlock();return true;
}
extern "C" bool __cdecl FlAnalyzerRequest(const Request* request,uint32_t bytes){
    if(!request || bytes!=sizeof(*request) || request->action<1 || request->action>static_cast<uint32_t>(Action::Stacks) || request->text[127])return false;
    Service& s=Get();std::unique_lock<std::mutex> lock(s.mutex,std::try_to_lock);
    if(!lock.owns_lock() || !s.initialized)return false;
    if(s.requestWrite-s.requestRead==16){++s.requestDrops;return false;}
    s.requests[s.requestWrite++%16]=*request;SetEvent(s.wake);return true;
}
extern "C" bool __cdecl FlAnalyzerView(ViewSnapshot* out,uint32_t bytes){
    if(!out || bytes!=sizeof(*out) || out->version!=1)return false;
    Service& s=Get();std::unique_lock<std::mutex> lock(s.mutex,std::try_to_lock);
    if(!lock.owns_lock() || !s.initialized)return false;
    if(memory.gate.test_and_set(std::memory_order_acquire))return false;
    *out={};out->memory=memory.snapshot;MemoryUnlock();
    auto& d=out->detail;d.base.version=2;d.base.bytes=sizeof(SnapshotV2);d.base.cpu=s.snapshot;d.base.renderer=s.gpuStatus;d.renderer=s.renderer;
    std::copy(std::begin(s.gpuTotals),std::end(s.gpuTotals),std::begin(d.base.gpu));
    out->controlSerial=s.controlSerial;out->lastAction=s.lastAction;out->lastSuccess=s.lastSuccess;out->requestDrops=s.requestDrops;
    out->startQpc=s.start;out->endQpc=Now();out->triggerQpc=s.triggerQpc;out->thresholdMs=s.thresholdMs;
    const auto base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
    const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    out->buildIdentity=(uint64_t(nt->FileHeader.TimeDateStamp)<<32)|nt->OptionalHeader.SizeOfImage;
    memcpy(out->scene,s.scene,128);memcpy(out->settings,s.settings,128);
    out->bookmarkCount=s.bookmarkCount;out->bookmarkDrops=s.bookmarkDrops;memcpy(out->bookmarks,s.bookmarks,sizeof(s.bookmarks));
    const auto count=std::min<uint64_t>(s.count,ViewEvents);out->omittedEvents=s.count-count;
    for(uint64_t i=s.count-count;i<s.count;++i)out->events[out->eventCount++]=s.history[i%History];
    return true;
}
