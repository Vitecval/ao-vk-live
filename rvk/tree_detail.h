#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rvk::foliage {
inline uint32_t DetailCount(uint32_t total,float distance,float detailDistance,bool distant) {
    const float reach=std::max(detailDistance,1.f);
    if(!distant){const float keep=std::clamp((reach-distance)/(.5f*reach),0.f,1.f);return uint32_t(float(total)*keep*keep);}
    // All loaded trees keep an enhanced crown. Lower distant geometry cost,
    // rather than restoring the old canopy sheets at the near-detail limit.
    const float detailRange=std::max(reach*.5f,15.f);
    const float share=std::clamp(std::pow(detailRange/std::max(distance,detailRange),1.6f),.06f,1.f);
    return std::min(total,std::max(std::min(total,64u),uint32_t(float(total)*share)));
}
}
