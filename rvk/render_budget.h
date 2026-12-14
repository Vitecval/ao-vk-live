#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace rvk::budget {
inline bool OptionalImageFits(uint64_t usage,uint64_t budget,uint64_t bytes) {
    if(!budget)return true; // memory-budget extension supplied no limit
    if(usage>budget || bytes>budget-usage)return false;
    return budget-usage-bytes >= (128ull<<20);
}
// Device-local BAR/aperture heaps can be permanently over the driver's tiny
// reported budget while the actual texture heap has gigabytes available.
// Apply image pressure to the largest local heap, including a UMA single heap.
inline uint32_t MaterialHeap(const uint64_t* sizes,const bool* local,uint32_t count) {
    uint32_t selected=count;
    for(uint32_t i=0;i<count;++i)
        if(local[i] && (selected==count || sizes[i]>sizes[selected]))selected=i;
    return selected;
}
inline uint64_t MaterialExcess(uint64_t usage,uint64_t budget,uint64_t blockBytes=0,uint64_t allocationBytes=0) {
    // Space already reserved by our allocator is reusable by new images. It
    // does not require another driver allocation. Counting those free ranges
    // as live images repeatedly evicts/reloads textures without freeing blocks.
    const uint64_t reusable=blockBytes>allocationBytes ? blockBytes-allocationBytes:0;
    usage-=std::min(usage,reusable);
    // Do not churn cached maps merely because driver-owned VMA blocks keep
    // usage around 85-90%. Leave useful flight/turnaround residency intact.
    // Real pressure still retires cold sets in bounded batches.
    const uint64_t trigger=budget*92/100, target=budget*88/100;
    return budget && usage>trigger ? usage-target:0;
}
// This limit is a trim target for idle HD maps. The visible working set may
// exceed it. Give larger GPUs more room for maps from recently visited areas.
inline uint64_t MaterialCacheExcess(uint64_t bytes, uint64_t heapSize) {
    if (!heapSize) return 0;
    const uint64_t limit = std::clamp<uint64_t>(heapSize / 5, 512ull << 20, 3ull << 30);
    return bytes > limit ? bytes - limit : 0;
}
// Whole smoke steps cannot be interrupted. Bound their cubic grid cost first,
// then spread due steps across frames instead of letting overdue work bypass it.
inline uint32_t SmokeCells(uint32_t requested,float ms,float scale) {
    if(ms<=0.f)return requested;
    const float cells=std::cbrt(std::max(ms,.05f)/(std::max(scale,.1f)*1.e-6f));
    const uint32_t cap=uint32_t(std::max(32.f,std::floor(cells/16.f)*16.f));
    return std::min(requested,cap);
}
inline float SmokeScale(float previous,double measured,double estimate) {
    const float sample=float(std::clamp(measured/std::max(estimate,1.e-6),.1,256.));
    // Learn an underestimate promptly; recover more slowly to avoid oscillation.
    return std::clamp(previous+(sample-previous)*(sample>previous?.5f:.02f),.1f,256.f);
}
inline bool MaterialCold(uint64_t frame, uint64_t published, uint64_t drawn, uint64_t idleFrames = 180) {
    const uint64_t used=std::max(published,drawn);
    return frame > used && frame - used > idleFrames;
}
}
