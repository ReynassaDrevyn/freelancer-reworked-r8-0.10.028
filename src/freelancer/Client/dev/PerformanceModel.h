#pragma once
#include "analyzer_view.h"
#include <array>
namespace dev {
struct Hotspot {double mean=0,p95=0,p99=0;uint64_t samples=0;};
struct PerformanceModel {
    analyzer::ViewSnapshot view{},reference{};
    bool available=false,hasReference=false;
    uint64_t nextRefresh=0,queueDrops=0;
    unsigned read=0,write=0;
    analyzer::Request queue[16]{};
    std::array<unsigned,analyzer::LegacyIdCount> order{};
    std::array<std::array<double,256>,analyzer::LegacyIdCount> samples{};
    Hotspot hotspots[analyzer::LegacyIdCount]{};
    float frameMs[256]{};unsigned frameCount=0;
    analyzer::Event tree[256]{};int treeParent[256]{};unsigned treeCount=0;
    char scene[128]{},settings[128]{},bookmark[96]{"Bookmark"};
    int duration=30,spikeMs=50,shortcut=0,stackStride=16;
    int requestedTab=-1;
    bool stacks=false;
    bool Queue(analyzer::Action action,uint32_t seconds=0,uint64_t value=0,const char* text="");
    void Tick(bool refreshView=true);
    void Prepare();
    const char* ComparisonIssue()const;
};
const char* AnalyzerName(unsigned id);
bool AnalyzerIsCounter(unsigned id);
}
