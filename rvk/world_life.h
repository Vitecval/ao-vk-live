#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rvk::life {
inline uint32_t Hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
}
inline float Unit(uint32_t x) { return float(Hash(x) >> 8) / 16777216.f; }
inline uint32_t Site(float x,float y,float z) {
    auto cell=[](float p){return uint32_t(int32_t(std::floor(std::clamp(p,-1e6f,1e6f)*4.f)));};
    return Hash(cell(x)*73856093u ^ cell(y)*83492791u ^ cell(z)*19349663u);
}
inline float Ease(float a,float b,float x) {
    const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);
}
// A stable fixture identity, independent of draw order and frame rate. Only
// about one in nineteen lamps has a fault; a soft dip and a slow recovery,
// separated by several minutes. No rapid full-screen or synchronized flashes.
inline float LampGain(uint32_t site,double clock) {
    const float variation=.93f+.13f*Unit(site);
    if(Hash(site+31u)%19u)return variation;
    const double period=300.+180.*double(Unit(site+71u));
    const float t=float(std::fmod(std::max(clock,0.)+period*Unit(site+83u),period));
    const float dip=Ease(0.f,1.1f,t)*(1.f-Ease(1.5f,5.5f,t));
    return variation*(1.f-.68f*dip);
}
inline float EventEnvelope(double clock,double period,float duration,uint32_t seed) {
    const float t=float(std::fmod(std::max(clock,0.)+period*Unit(seed),period));
    return Ease(0.f,1.f,t)*(1.f-Ease(duration-2.f,duration,t));
}
inline float DripAmount(float wetness,float rain) {
    return std::clamp(wetness,0.f,1.f)*(.35f+.65f*std::clamp(rain,0.f,1.f));
}
inline void AccumulateRain(float dt,float target,float& wet,float& puddles) {
    dt=std::clamp(dt,0.f,.25f);target=std::clamp(target,0.f,1.f);
    wet+=(target-wet)*(1.f-std::exp(-dt/(target>wet?25.f:240.f)));
    const float fill=target*target;
    puddles+=(fill-puddles)*(1.f-std::exp(-dt/(fill>puddles?90.f:600.f)));
    if(target==0 && wet<.001f)wet=0;
    if(target==0 && puddles<.001f)puddles=0;
}
}
