// Included by the sole DACOM service, after its clock/config helpers.
constexpr unsigned AllocationCapacity=4096, AllocationProbes=32;
struct AtomicMemoryTotals {
    std::atomic<uint64_t> liveBytes{0},liveCount{0},allocations{0},frees{0},allocatedBytes{0},freedBytes{0};
    MemoryTotals Read()const{return {liveBytes.load(),liveCount.load(),allocations.load(),frees.load(),allocatedBytes.load(),freedBytes.load()};}
};
struct MemoryState {
    AtomicMemoryTotals owners[MemoryOwners];
    std::atomic_flag gate=ATOMIC_FLAG_INIT;
    std::unique_ptr<AllocationSample[]> table;
    MemorySnapshot snapshot{};
    std::atomic<uint64_t> dropped{0},serial{0};
    uint64_t nextPoll=0,previousCpu=0,previousQpc=0;
    bool stacks=false;unsigned sampleEvery=16;
} memory;
thread_local bool insideAllocation=false;
void MemoryLock(){while(memory.gate.test_and_set(std::memory_order_acquire))std::this_thread::yield();}
void MemoryUnlock(){memory.gate.clear(std::memory_order_release);}
void MemoryRows(){
    auto& s=memory.snapshot;s.sampleCount=0;s.tableLive=0;
    if(memory.table)for(unsigned i=0;i<AllocationCapacity;++i){
        const auto& row=memory.table[i];if(!row.address)continue;++s.tableLive;
        if(s.sampleCount<AllocationSamples)s.samples[s.sampleCount++]=row;
    }
}
void MemoryStop(){
    MemoryLock();if(memory.table)MemoryRows();memory.table.reset();memory.snapshot.tableBytes=0;
    for(unsigned i=0;i<MemoryOwners;++i)memory.snapshot.owners[i]=memory.owners[i].Read();
    memory.snapshot.dropped=memory.dropped.load();MemoryUnlock();
}
bool MemoryStart(uint64_t epoch,bool focused){
    MemoryLock();memory.table.reset();
    if(focused){try{memory.table=std::make_unique<AllocationSample[]>(AllocationCapacity);}catch(...){MemoryUnlock();return false;}}
    memory.snapshot={};auto& s=memory.snapshot;s.epoch=epoch;s.stackEnabled=focused && memory.stacks;
    s.sampleEvery=memory.sampleEvery;s.tableBytes=memory.table?sizeof(AllocationSample)*AllocationCapacity:0;
    for(unsigned i=0;i<MemoryOwners;++i)s.owners[i]=s.baseline[i]=memory.owners[i].Read();
    memory.dropped=0;memory.nextPoll=memory.previousQpc=memory.previousCpu=0;MemoryUnlock();return true;
}
void MemoryPoll(uint64_t frequency){
    auto now=Now();if(now<memory.nextPoll)return;memory.nextPoll=now+frequency;
    PROCESS_MEMORY_COUNTERS_EX counters{};counters.cb=sizeof(counters);
    bool ok=GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),sizeof(counters))!=0;
    MemoryLock();auto& s=memory.snapshot;s.qpc=now;s.processValid=ok?1:3;
    s.privateCommit=ok?counters.PrivateUsage:0;s.workingSet=ok?counters.WorkingSetSize:0;
    if(memory.table)MemoryRows();s.dropped=memory.dropped.load();
    for(unsigned i=0;i<MemoryOwners;++i)s.owners[i]=memory.owners[i].Read();
    FILETIME created{},exited{},kernel{},user{};
    if(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){
        uint64_t cpu=(uint64_t(kernel.dwHighDateTime)<<32)+kernel.dwLowDateTime+(uint64_t(user.dwHighDateTime)<<32)+user.dwLowDateTime;
        s.processCpuValid=memory.previousQpc?1:0;
        if(memory.previousQpc && now>memory.previousQpc)s.processCpuPartsPerMillion=uint64_t((cpu-memory.previousCpu)*double(frequency)/(now-memory.previousQpc)/10.);
        memory.previousCpu=cpu;memory.previousQpc=now;
    }else s.processCpuValid=3;
    auto& point=s.history[s.historyCount++%256];point={};point.qpc=now;point.privateCommit=s.privateCommit;point.workingSet=s.workingSet;
    for(unsigned i=0;i<MemoryOwners;++i)point.ownerBytes[i]=s.owners[i].liveBytes;
    auto render=ReadRenderer(s.epoch);point.gpuEstimate=render.totals.estimatedBytes;point.dxgiUsage=render.localUsage;
    point.validity=(ok?1:0)|(render.epoch?2:0)|(render.localStatus==1?4:0);
    MemoryUnlock();
}
void AllocationChange(uint32_t owner,const void* before,uint64_t oldBytes,const void* after,uint64_t newBytes,const void* caller){
    if(owner>=MemoryOwners || insideAllocation || (!before && !after))return;
    insideAllocation=true;
    auto& totals=memory.owners[owner];
    if(before){totals.liveBytes.fetch_sub(oldBytes);totals.liveCount.fetch_sub(1);++totals.frees;totals.freedBytes.fetch_add(oldBytes);}
    if(after){totals.liveBytes.fetch_add(newBytes);++totals.liveCount;++totals.allocations;totals.allocatedBytes.fetch_add(newBytes);}
    const auto c=config.load(std::memory_order_acquire);
    if((c&3)!=2){insideAllocation=false;return;}
    if(memory.gate.test_and_set(std::memory_order_acquire)){++memory.dropped;insideAllocation=false;return;}
    if(!memory.table || (c>>2)!=memory.snapshot.epoch || c!=config.load()){MemoryUnlock();insideAllocation=false;return;}
    auto find=[&](const void* address,bool empty)->AllocationSample*{
        auto key=reinterpret_cast<uintptr_t>(address);unsigned slot=unsigned((key>>4)^(key>>16)^owner*2654435761u)%AllocationCapacity;
        AllocationSample* free=nullptr;
        for(unsigned n=0;n<AllocationProbes;++n){auto& row=memory.table[(slot+n)%AllocationCapacity];
            if(row.address==key && row.owner==owner)return &row;
            if(!row.address && !free)free=&row;
        }
        return empty?free:nullptr;
    };
    if(before){if(auto row=find(before,false))*row={};else ++memory.snapshot.unknownFrees;}
    if(after){
        if(auto row=find(after,true)){
            *row={};row->address=reinterpret_cast<uintptr_t>(after);row->bytes=newBytes;row->generation=++memory.serial;
            row->epoch=c>>2;row->owner=owner;
            if(memory.stacks && row->generation%memory.sampleEvery==0){
                // A direct caller remains useful when optimized x86 cannot unwind.
                if(caller)row->stack[row->depth++]=reinterpret_cast<uintptr_t>(caller);
                void* stack[AllocationStackDepth]{};unsigned count=CaptureStackBackTrace(2,AllocationStackDepth,stack,nullptr);
                if(!count)++memory.snapshot.stackUnwindFailures;
                for(unsigned i=0;i<count && row->depth<AllocationStackDepth;++i)
                    if(stack[i]!=caller)row->stack[row->depth++]=reinterpret_cast<uintptr_t>(stack[i]);
            }
        }else ++memory.dropped;
    }
    MemoryUnlock();insideAllocation=false;
}
