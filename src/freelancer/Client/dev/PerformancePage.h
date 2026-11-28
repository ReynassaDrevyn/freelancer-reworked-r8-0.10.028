#pragma once
#include "PerformanceModel.h"
#include "imgui.h"
#include <algorithm>
#include <cfloat>
namespace dev {
inline void DrawSpanTree(const PerformanceModel& m,int parent,unsigned depth=0){
    if(depth>=32){ImGui::TextUnformatted("Tree depth clipped at 32");return;}
    for(unsigned i=0;i<m.treeCount;++i)if(m.treeParent[i]==parent){
        auto& e=m.tree[i];bool children=false;for(unsigned j=0;j<m.treeCount;++j)children|=m.treeParent[j]==int(i);
        ImGui::PushID(int(i));bool open=ImGui::TreeNodeEx("span",children?0:ImGuiTreeNodeFlags_Leaf,"T%u F%llu %s %.3f ms%s",e.thread,e.frame,AnalyzerName(e.id),m.view.detail.base.cpu.frequency?(e.end-e.begin)*1000./m.view.detail.base.cpu.frequency:0,(parent<0 && e.parent)?" [parent outside view]":"");
        if(open){if(children)DrawSpanTree(m,int(i),depth+1);ImGui::TreePop();}ImGui::PopID();
    }
}
inline void DrawPerformance(PerformanceModel& m){
    using namespace analyzer;
    auto& v=m.view;auto& c=v.detail.base.cpu;auto& r=v.detail.renderer;auto& g=v.detail.base.renderer;
    static const char* states[]={"Idle","Recording","Finalizing","Stopped","Armed"};
    ImGui::Text("%s | %s | recording continues with F10 hidden",c.state<5?states[c.state]:"Unknown",c.mode==2?"Focused":c.mode==1?"Overview":"Off");
    if(!m.available)ImGui::TextUnformatted("Waiting for analyzer snapshot.");
    if(ImGui::Button("Start Overview"))m.Queue(Action::Overview);
    ImGui::SameLine();if(ImGui::Button("Start Focused"))m.Queue(Action::Focused,unsigned(m.duration));
    ImGui::SameLine();if(ImGui::Button("Stop"))m.Queue(Action::Stop);
    ImGui::SameLine();if(ImGui::Button("Export stopped capture"))m.Queue(Action::Export);
    ImGui::Text("Control #%llu: %s | queued %u | queue losses %llu",v.controlSerial,v.lastSuccess?"completed":"not completed / no request",m.write-m.read,m.queueDrops+v.requestDrops);
    if(!ImGui::BeginTabBar("PerformanceViews"))return;
    const double ticks=c.frequency?1000.0/c.frequency:0;
    if(ImGui::BeginTabItem("Overview",nullptr,m.requestedTab==0?ImGuiTabItemFlags_SetSelected:0)){
        const auto& f=c.totals[0];const auto& h=m.hotspots[0];
        ImGui::Text("Frames since start: %llu | elapsed frame mean %.3f ms",f.calls,f.calls?f.inclusive*ticks/f.calls:0);
        ImGui::Text("Retained frame sample: %llu | p95 %.3f / p99 %.3f ms",h.samples,h.p95,h.p99);
        ImGui::PlotLines("Recent frame ms",m.frameMs,int(m.frameCount),0,nullptr,0,FLT_MAX,ImVec2(0,100));
        ImGui::TextWrapped("CPU elapsed scopes include waits. Overlapping threads and GPU work are separate evidence. Uninstrumented work is unknown; scope elapsed time is not CPU utilization.");
        ImGui::Text("Records %llu | lost %llu | clipped %llu | evicted %llu",c.records,c.dropped,c.clipped,c.evicted);
        ImGui::Text("Process commit %.2f MiB | working set %.2f MiB | validity %llu",v.memory.privateCommit/1048576.,v.memory.workingSet/1048576.,v.memory.processValid);
        ImGui::Text("Process CPU %.2f%% of one core | validity %llu (thread utilization unknown)",v.memory.processCpuPartsPerMillion/10000.,v.memory.processCpuValid);
        ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("CPU",nullptr,m.requestedTab==1?ImGuiTabItemFlags_SetSelected:0)){
        ImGui::TextUnformatted("Sorted by total self time; means/percentiles use up to 256 retained spans per scope.");
        if(ImGui::BeginTable("Hotspots",8,ImGuiTableFlags_Borders|ImGuiTableFlags_ScrollY,ImVec2(0,210))){
            for(auto label:{"Scope","Calls","Inclusive ms","Self ms","p95 ms","p99 ms","Mean ms/call","Calls/frame"})ImGui::TableSetupColumn(label);
            ImGui::TableHeadersRow();for(auto id:m.order){auto& t=c.totals[id];if(!t.calls || AnalyzerIsCounter(id))continue;
                ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(AnalyzerName(id));ImGui::TableNextColumn();ImGui::Text("%llu",t.calls);
                ImGui::TableNextColumn();ImGui::Text("%.3f",t.inclusive*ticks);ImGui::TableNextColumn();ImGui::Text("%.3f",t.self*ticks);
                ImGui::TableNextColumn();ImGui::Text("%.3f",m.hotspots[id].p95);ImGui::TableNextColumn();ImGui::Text("%.3f",m.hotspots[id].p99);
                ImGui::TableNextColumn();ImGui::Text("%.3f",t.inclusive*ticks/t.calls);ImGui::TableNextColumn();ImGui::Text("%.2f",c.totals[0].calls?double(t.calls)/c.totals[0].calls:0);
            }ImGui::EndTable();
        }
        if(ImGui::TreeNode("Recent call tree (up to 256 spans)")){DrawSpanTree(m,-1);ImGui::TreePop();}
        if(ImGui::TreeNode("Retained timeline / parent tree links")){
            ImGui::Text("Last %llu records; %llu omitted from this view. Parent IDs may refer to omitted spans.",v.eventCount,v.omittedEvents);
            ImGui::BeginChild("Timeline",ImVec2(0,160),ImGuiChildFlags_Borders);
            for(uint64_t i=0;i<v.eventCount;++i){const auto& e=v.events[i];if(e.kind!=Span)continue;
                ImGui::Text("T%u F%llu %s %.3f ms | node %llu parent %llu%s",e.thread,e.frame,AnalyzerName(e.id),(e.end-e.begin)*ticks,e.serial,e.parent,(e.flags&Wait)?" [wait]":"");
            }ImGui::EndChild();ImGui::TreePop();
        }ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("GPU",nullptr,m.requestedTab==2?ImGuiTabItemFlags_SetSelected:0)){
        ImGui::Text("RP11 capability %llu (0 unknown, 1 supported, 2 unsupported); RP8 timings unavailable",g.capability);
        for(unsigned i=0;i<GpuIdCount;++i){auto& t=v.detail.base.gpu[i];ImGui::Text("%s: %llu samples, mean %.3f ms, max %.3f ms",AnalyzerName(LegacyIdCount+i),t.calls,t.calls?t.value/1000000./t.calls:0,t.maximum/1000000.);}
        for(unsigned index=0;index<WorldGpuCount;++index){
            const auto id=static_cast<unsigned>(WorldGpuId(index));
            uint64_t count=0,total=0;
            for(uint64_t i=0;i<v.eventCount;++i){
                const auto& e=v.events[i];
                if(e.kind==GpuDuration && e.id==id){++count;total+=e.value;}
            }
            if(count)
                ImGui::Text("%s: %.3f ms mean (%llu recent samples)",AnalyzerName(id),total/1000000./count,count);
        }
        ImGui::TextWrapped("Scene includes post-processing and in-scene UI. Submission envelope overlaps passes; do not add it to them. GPU durations use original frame IDs, not CPU timestamps.");
        ImGui::Text("Pending %llu | pool loss %llu | invalid %llu | disjoint %llu | cancelled %llu",g.pending,g.poolLost,g.invalid,g.disjoint,g.cancelled);
        ImGui::Text("DXGI local %.2f / %.2f MiB (status %llu), nonlocal %.2f / %.2f MiB (status %llu)",r.localUsage/1048576.,r.localBudget/1048576.,r.localStatus,r.nonlocalUsage/1048576.,r.nonlocalBudget/1048576.,r.nonlocalStatus);
        ImGui::Text("Budget sample age %.2f s | adapter %llx",r.budgetQpc && c.frequency?(v.endQpc-r.budgetQpc)/double(c.frequency):0,r.adapterLuid);
        ImGui::TextUnformatted("Status 0 unknown, 1 valid, 2 unsupported, 3 failed. Usage/budget are process values.");ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Memory",nullptr,m.requestedTab==3?ImGuiTabItemFlags_SetSelected:0)){
        float history[256]{};unsigned count=unsigned(std::min<uint64_t>(v.memory.historyCount,256));
        unsigned valid=0;for(unsigned i=0;i<count;++i){auto& point=v.memory.history[(v.memory.historyCount-count+i)%256];if(point.validity&1)history[valid++]=float(point.privateCommit/1048576.);}
        if(valid!=count)ImGui::TextUnformatted("Missing process samples omitted from this graph.");
        ImGui::PlotLines("Commit MiB (1 Hz, last 256 samples)",history,int(valid),0,nullptr,0,FLT_MAX,ImVec2(0,70));
        static const char* owners[]={"RP11 CPU buffers","ReadFile MEM ownership","ximage temporary"};
        for(unsigned i=0;i<MemoryOwners;++i){auto& t=v.memory.owners[i];auto& b=v.memory.baseline[i];
            ImGui::Text("%s: %.2f KiB / %llu live | baseline %.2f KiB | change %+.2f KiB",owners[i],t.liveBytes/1024.,t.liveCount,b.liveBytes/1024.,(double(t.liveBytes)-double(b.liveBytes))/1024.);
            ImGui::Text("  observed allocation/free calls %llu / %llu",t.allocations-b.allocations,t.frees-b.frees);
        }
        ImGui::Text("RP11 GPU owner refs %llu, texture/buffer estimate %.2f MiB",r.totals.live,r.totals.estimatedBytes/1048576.);
        ImGui::TextWrapped("Payload estimates, process commit, working set and DXGI usage overlap: do not add them. Baseline stacks are unknown. Other allocator paths are uninstrumented.");
        ImGui::Text("Focused tracked %llu | shown %llu | losses %llu | unknown frees %llu",v.memory.tableLive,v.memory.sampleCount,v.memory.dropped,v.memory.unknownFrees);
        ImGui::Text("Stack unwind failures %llu: affected samples retain the direct caller only",v.memory.stackUnwindFailures);
        ImGui::BeginChild("Allocations",ImVec2(0,150),ImGuiChildFlags_Borders);
        for(unsigned i=0;i<v.memory.sampleCount;++i){auto& a=v.memory.samples[i];ImGui::Text("owner %u | %llu bytes | generation %llu | address %llx | %u stack frames",a.owner,a.bytes,a.generation,a.address,a.depth);}
        ImGui::EndChild();ImGui::TextUnformatted("Resolve exported stacks offline against exact module/PDB identities.");ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Workload",nullptr,m.requestedTab==4?ImGuiTabItemFlags_SetSelected:0)){
        auto& t=r.totals;auto& b=r.baseline;
        ImGui::Text("RP11 capture draws %llu | primitives %llu | uploads %.2f KiB",t.draws-b.draws,t.primitives-b.primitives,(t.uploadBytes-b.uploadBytes)/1024.);
        ImGui::Text("Compile calls %llu | cache hits/misses/rejections %llu / %llu / %llu",t.compiles-b.compiles,t.cacheHits-b.cacheHits,t.cacheMisses-b.cacheMisses,t.cacheRejected-b.cacheRejected);
        ImGui::Text("Resource owner creations/releases %llu / %llu",t.created-b.created,t.released-b.released);
        ImGui::TextUnformatted("Direct ImGui submissions are outside these RP11-owned counters.");
        for(unsigned i=0;i<LegacyIdCount;++i)if(AnalyzerIsCounter(i)){auto& t=c.totals[i];ImGui::Text("%s: sum %llu | observations %llu | max %llu",AnalyzerName(i),t.value,t.calls,t.maximum);}
        ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Capture",nullptr,m.requestedTab==5?ImGuiTabItemFlags_SetSelected:0)){
        ImGui::InputInt("Focused seconds (1..3600)",&m.duration);m.duration=std::clamp(m.duration,1,3600);
        ImGui::InputInt("Spike threshold ms",&m.spikeMs);m.spikeMs=std::clamp(m.spikeMs,1,10000);
        if(ImGui::Button("Arm spike trigger"))m.Queue(Action::Arm,0,m.spikeMs);
        ImGui::TextWrapped("Requests 10 s before and 5 s after a non-loading/non-inactive frame spike. Actual retained time is limited by the event budget; totals include all work since arming.");
        if(v.eventCount && c.frequency){uint64_t earliest=v.events[0].begin,latest=earliest;for(uint64_t i=0;i<v.eventCount;++i){earliest=(std::min)(earliest,v.events[i].begin);latest=(std::max)(latest,v.events[i].end);}ImGui::Text("Visible retained window %.3f s (%llu omitted records)",(latest-earliest)/double(c.frequency),v.omittedEvents);}
        ImGui::InputText("Scene/save label",m.scene,sizeof(m.scene));ImGui::SameLine();if(ImGui::Button("Apply scene (stopped)"))m.Queue(Action::Scene,0,0,m.scene);
        ImGui::InputText("Settings/cap/Vsync/power label",m.settings,sizeof(m.settings));if(ImGui::Button("Apply settings (stopped)"))m.Queue(Action::Settings,0,0,m.settings);
        ImGui::InputText("Bookmark text",m.bookmark,sizeof(m.bookmark));ImGui::SameLine();if(ImGui::Button("Bookmark"))m.Queue(Action::Bookmark,0,0,m.bookmark);
        ImGui::Checkbox("Opt-in allocation stacks",&m.stacks);ImGui::InputInt("Stack stride",&m.stackStride);m.stackStride=std::clamp(m.stackStride,1,65536);
        if(ImGui::Button("Apply stack policy (stopped)"))m.Queue(Action::Stacks,m.stackStride,m.stacks);
        ImGui::InputInt("Capture shortcut: 0 off, F6..F9",&m.shortcut);if(m.shortcut!=0 && (m.shortcut<6 || m.shortcut>9))m.shortcut=0;
        ImGui::TextUnformatted("Shortcut choice is session-only. Capture always starts Off on launch.");
        for(unsigned i=0;i<v.bookmarkCount;++i)ImGui::Text("F%llu: %s",v.bookmarks[i].frame,v.bookmarks[i].text);
        ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Compare",nullptr,m.requestedTab==6?ImGuiTabItemFlags_SetSelected:0)){
        if(ImGui::Button("Keep stopped capture as A") && c.state==static_cast<unsigned>(State::Stopped)){m.reference=v;m.hasReference=true;}
        if(const char* issue=m.ComparisonIssue())ImGui::TextWrapped("Comparison warning: %s",issue);
        else {auto& a=m.reference.detail.base.cpu.totals[0];auto& b=c.totals[0];ImGui::Text("Same-process build, labels, mode, adapter and resolution. Frame mean A %.3f ms / B %.3f ms",a.calls?a.inclusive*ticks/a.calls:0,b.calls?b.inclusive*ticks/b.calls:0);}
        ImGui::TextWrapped("A/B uses a stopped snapshot from this process. Compare exported captures offline for full records and exact module/PDB identity checks. Matching labels do not prove identical workloads.");ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Coverage",nullptr,m.requestedTab==7?ImGuiTabItemFlags_SetSelected:0)){
        ImGui::Text("Service fixed storage %.2f MiB; focused table %.2f MiB; view bytes %zu",c.memoryBytes/1048576.,v.memory.tableBytes/1048576.,sizeof(v));
        ImGui::Text("Collector elapsed %.3f ms | export failures %llu | rejected threads %llu",c.collectorTicks*ticks,c.exportFailures,c.rejectedThreads);
        ImGui::TextWrapped("Disabled/Overview overhead needs independent reference measurements; these counters do not measure their entire own cost. Existing crash/log/heap diagnostics are separate. CPU/OS sampling unavailable: no reliable nonintrusive adapter in this batch. Thread utilization and uninstrumented function attribution remain unknown. Hardware acceptance remains pending.");
        ImGui::TextWrapped("Capture and exports are bounded; two 12 MiB export slots share the diagnostics ledger. A capture with missing data is not a complete trace. Missing symbols, allocations, passes and unsupported RP8 GPU timings are not zero cost.");ImGui::EndTabItem();
    }
    ImGui::EndTabBar();m.requestedTab=-1;
}
}
