#pragma once
#include "playtest_trace.h"
#include <cstdint>

namespace playtest {
// Infrequent, allocation-free heap inventory. No trace/CRT calls while a heap is locked.
// Busy heap bytes distinguish live allocations from retained free heap capacity.
inline void MemorySample(bool force = false) {
    if (!Enabled()) return;
    static ULONGLONG previous = 0;
    const ULONGLONG now = GetTickCount64();
    if (!force && now - previous < 15000) return;
    previous = now;
    analyzer::Scope memoryScope(analyzer::Id::MemoryInventory);
    LARGE_INTEGER start, end; QueryPerformanceCounter(&start);
    HANDLE heaps[128];
    const DWORD count = GetProcessHeaps(128, heaps);
    if (!count || count > 128) {
        Event("heap_sample_error", "heap_count=%lu error=%lu", count, GetLastError());
        return;
    }
    for (DWORD i = 0; i < count; ++i) {
        if (!HeapLock(heaps[i])) {
            Event("heap_sample_error", "heap=%p lock_error=%lu", heaps[i], GetLastError());
            continue;
        }
        PROCESS_HEAP_ENTRY entry{};
        unsigned long long busy = 0, free = 0, blocks = 0, committed = 0;
        // Coarse size buckets identify which allocation sizes accumulate, without
        // storing contents or turning every allocation into a trace event.
        unsigned long long buckets[6]{};
        while (HeapWalk(heaps[i], &entry)) {
            if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) {
                busy += entry.cbData; ++blocks;
                const DWORD n = entry.cbData;
                const unsigned bucket = n <= 64 ? 0 : n <= 256 ? 1 : n <= 1024 ? 2 :
                                        n <= 4096 ? 3 : n <= 65536 ? 4 : 5;
                buckets[bucket] += n;
            } else if (entry.wFlags & PROCESS_HEAP_REGION) {
                committed += entry.Region.dwCommittedSize;
            } else if (!(entry.wFlags & PROCESS_HEAP_UNCOMMITTED_RANGE)) {
                free += entry.cbData;
            }
        }
        const DWORD error = GetLastError();
        HeapUnlock(heaps[i]);
        Event("heap_sample", "heap=%p busy_bytes=%llu free_bytes=%llu blocks=%llu region_commit=%llu size_64=%llu size_256=%llu size_1024=%llu size_4096=%llu size_65536=%llu size_large=%llu complete=%d error=%lu",
              heaps[i], busy, free, blocks, committed, buckets[0], buckets[1], buckets[2],
              buckets[3], buckets[4], buckets[5], error == ERROR_NO_MORE_ITEMS, error);
    }
    MEMORY_BASIC_INFORMATION region{};
    uintptr_t address = 0;
    unsigned long long privateCommit = 0, mappedCommit = 0, imageCommit = 0;
    unsigned long long privateRegions = 0, largestPrivate = 0;
    while (VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region))) {
        if (region.State == MEM_COMMIT) {
            if (region.Type == MEM_PRIVATE) {
                privateCommit += region.RegionSize; ++privateRegions;
                if (region.RegionSize > largestPrivate) largestPrivate = region.RegionSize;
            } else if (region.Type == MEM_MAPPED) mappedCommit += region.RegionSize;
            else if (region.Type == MEM_IMAGE) imageCommit += region.RegionSize;
        }
        const uintptr_t next = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
        if (next <= address) break;
        address = next;
    }
    QueryPerformanceCounter(&end);
    Event("memory_sample", "private_commit=%llu mapped_commit=%llu image_commit=%llu private_regions=%llu largest_private=%llu elapsed_qpc=%lld",
          privateCommit, mappedCommit, imageCommit, privateRegions, largestPrivate, end.QuadPart-start.QuadPart);
}
}
