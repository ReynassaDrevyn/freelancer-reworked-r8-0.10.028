#include "PerformanceModel.h"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <cmath>
namespace dev {
const char* AnalyzerName(unsigned id){
    static const char* names[]={
#define ANALYZER_ID(n) #n,
#include "analyzer_registry.inc"
#undef ANALYZER_ID
    };return id<static_cast<unsigned>(analyzer::Id::Count)?names[id]:"Unknown";
}
bool AnalyzerIsCounter(unsigned id){
    using analyzer::Id;
    switch(static_cast<Id>(id)){
    case Id::FileReadBytes:case Id::FileReadRequestedBytes:case Id::SimulationDeltaUs:case Id::QueueDepth:
    case Id::Candidates:case Id::Matches:case Id::CacheHit:case Id::CacheMiss:case Id::FixtureCandidates:case Id::FixtureMatches:return true;
    default:return false;
    }
}
bool PerformanceModel::Queue(analyzer::Action action,uint32_t seconds,uint64_t value,const char* text){
    if(write-read==16){++queueDrops;return false;}
    auto& q=queue[write++%16];q={};q.action=static_cast<uint32_t>(action);q.seconds=seconds;q.value=value;
    strncpy_s(q.text,text,_TRUNCATE);return true;
}
void PerformanceModel::Tick(bool refreshView){
    // Only this tick contacts the service. Drawing mutates just the local queue.
    for(unsigned n=0;n<16 && read!=write;++n){
        if(!FlAnalyzerRequest(&queue[read%16],sizeof(analyzer::Request)))break;
        ++read;
    }
    if(!refreshView)return; // hidden panels do not copy/sort retained capture data
    LARGE_INTEGER now,freq;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&freq);
    if(uint64_t(now.QuadPart)<nextRefresh)return;
    nextRefresh=now.QuadPart+freq.QuadPart/10;
    if(FlAnalyzerView(&view,sizeof(view))){available=true;Prepare();}
}
void PerformanceModel::Prepare(){
    frameCount=0;treeCount=0;
    unsigned counts[analyzer::LegacyIdCount]{};
    const double scale=view.detail.base.cpu.frequency?1000.0/view.detail.base.cpu.frequency:0;
    for(uint64_t i=0;i<view.eventCount;++i){auto& e=view.events[i];
        if(e.kind!=analyzer::Span || e.id>=analyzer::LegacyIdCount)continue;
        auto& n=counts[e.id];samples[e.id][n++%256]=double(e.end-e.begin)*scale;
        if(e.id==static_cast<unsigned>(analyzer::Id::Frame))frameMs[frameCount++%256]=float(double(e.end-e.begin)*scale);
    }
    if(frameCount>256)std::rotate(std::begin(frameMs),std::begin(frameMs)+frameCount%256,std::end(frameMs));
    frameCount=(std::min)(frameCount,256u);
    for(uint64_t i=view.eventCount;i>0 && treeCount<256;--i)if(view.events[i-1].kind==analyzer::Span)tree[treeCount++]=view.events[i-1];
    for(unsigned i=0;i<treeCount;++i){treeParent[i]=-1;if(!tree[i].parent)continue;
        for(unsigned j=0;j<treeCount;++j)if(i!=j && tree[i].thread==tree[j].thread && tree[i].parent==tree[j].serial){treeParent[i]=int(j);break;}
    }
    for(unsigned i=0;i<analyzer::LegacyIdCount;++i){
        order[i]=i;auto n=(std::min)(counts[i],256u);auto& h=hotspots[i];h={};h.samples=n;
        if(n){std::sort(samples[i].begin(),samples[i].begin()+n);double total=0;for(unsigned j=0;j<n;++j)total+=samples[i][j];h.mean=total/n;h.p95=samples[i][unsigned(std::ceil(n*.95))-1];h.p99=samples[i][unsigned(std::ceil(n*.99))-1];}
    }
    std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b){return view.detail.base.cpu.totals[a].self>view.detail.base.cpu.totals[b].self;});
}
const char* PerformanceModel::ComparisonIssue()const{
    if(!hasReference)return "Save a stopped reference first.";
    auto& a=view;auto& b=reference;
    if(a.detail.base.cpu.state!=static_cast<unsigned>(analyzer::State::Stopped) || b.detail.base.cpu.state!=static_cast<unsigned>(analyzer::State::Stopped))return "Both captures must be stopped.";
    if(!a.detail.base.cpu.frequency || !b.detail.base.cpu.frequency || !a.detail.base.cpu.totals[0].calls || !b.detail.base.cpu.totals[0].calls)return "Recorded frame data unavailable.";
    if(!*a.scene || !*b.scene || !*a.settings || !*b.settings)return "Unknown scene/settings: comparison is not qualified.";
    if(a.architecture!=b.architecture || a.buildIdentity!=b.buildIdentity)return "Architecture or executable build differs.";
    if(a.detail.base.cpu.mode!=b.detail.base.cpu.mode || a.memory.stackEnabled!=b.memory.stackEnabled || a.memory.sampleEvery!=b.memory.sampleEvery)return "Capture mode or stack policy differs.";
    if(strcmp(a.scene,b.scene) || strcmp(a.settings,b.settings))return "Scene/settings labels differ.";
    auto& x=a.detail.renderer;auto& y=b.detail.renderer;
    if(!x.epoch || !y.epoch || !x.adapterLuid || !y.adapterLuid || !x.width || !x.height || !y.width || !y.height)return "Renderer/adapter/resolution metadata unavailable.";
    if(x.width!=y.width || x.height!=y.height || x.adapterLuid!=y.adapterLuid)return "Resolution or adapter differs.";
    for(auto capture:{&a,&b}){
        auto& cpu=capture->detail.base.cpu;auto& gpu=capture->detail.base.renderer;
        if(cpu.dropped || cpu.clipped || cpu.evicted || cpu.rejectedThreads || cpu.pendingScopes || capture->memory.dropped || gpu.poolLost || gpu.invalid || gpu.disjoint || gpu.cancelled || gpu.pending)return "Capture loss/incomplete samples: inspect coverage before comparing.";
    }
    return nullptr;
}
}
