#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rvk::foliage {
inline float SmoothCoverage(float fraction) {
    const float t=std::clamp(fraction,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
inline float CanopyAppearance(double now,double bakedAt,bool smooth) {
    return smooth ? SmoothCoverage(float((now-bakedAt)/.55)) : 1.f;
}
inline float DetailBudget(uint32_t total,float distance,float detailDistance,bool distant,bool smooth) {
    const float reach=std::max(detailDistance,1.f);
    if(!distant){
        const float keep=std::clamp((reach-distance)/(.5f*reach),0.f,1.f);
        return float(total)*keep*keep*(smooth ? 3.f-2.f*keep : 1.f);
    }
    // All loaded trees keep an enhanced crown. Lower distant geometry cost,
    // rather than restoring the old canopy sheets at the near-detail limit.
    const float detailRange=std::max(reach*.5f,15.f);
    const float share=std::clamp(std::pow(detailRange/std::max(distance,detailRange),1.6f),.06f,1.f);
    const float transition=SmoothCoverage((distance-detailRange)/(.5f*detailRange));
    const float coverage=smooth ? 1.f+(share-1.f)*transition : share;
    return std::min(float(total),std::max(float(std::min(total,64u)),float(total)*coverage));
}
}
