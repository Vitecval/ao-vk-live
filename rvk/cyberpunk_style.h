#pragma once
#include "area_profiles.h"
#include "area_haze.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace rvk::cyberpunk {
// A reversible lighting/effects look. Geometry, resolution, shadow-map counts,
// weather selection, clocks, artwork selections and audio are never changed.
struct Override { const char* key; float target; bool discrete; };
inline constexpr Override kOverrides[] = {
    {"RVK_Hdr",1,true},{"RVK_PixelLight",1,true},{"RVK_LightOver",1,true},
    {"RVK_NormalMaps",1,true},{"RVK_Pbr",1,true},{"RVK_Albedo",1,true},
    {"RVK_WorldLife",1,true},{"RVK_SkyStyle",1,true},{"RVK_WindowDepth",2,true},
    {"RVK_WindowActivity",1,true},{"RVK_LightGlowOn",1,true},{"RVK_LightGlow",.8f,false},
    {"RVK_PtLight",.40f,false},{"RVK_PbrGlow",1.f,false},
    {"RVK_BloomOn",1,true},{"RVK_Bloom",.7f,false},{"RVK_BloomThr",.8f,false},
    {"RVK_BloomWide",.45f,false},{"RVK_NeonSat",.95f,false},
    {"RVK_NightOn",1,true},{"RVK_NightGlow",.9f,false},
    {"RVK_AoOn",1,true},{"RVK_Ao",1.25f,false},{"RVK_GiOn",1,true},{"RVK_Gi",.8f,false},
    {"RVK_VolOn",1,true},{"RVK_Volume",.55f,false},{"RVK_VolHaze",.6f,false},
    {"RVK_SsrOn",1,true},{"RVK_Ssr",1.f,false},{"RVK_SsrGloss",.85f,false},
    {"RVK_SsrWater",.35f,false},{"RVK_SsrWet",.65f,false},
    {"RVK_Atmos",1,true},{"RVK_HazeMode",1,true},{"RVK_FarHaze",.65f,false},
    {"RVK_Mist",1.f,false},{"RVK_FogBanks",.7f,false},
    {"RVK_GradeOn",1,true},{"RVK_Saturation",1.04f,false},{"RVK_Contrast",1.05f,false},
    {"RVK_Warmth",0.f,false},{"RVK_NightTint",.08f,false},{"RVK_GoldenHour",.25f,false},
    {"RVK_LutAmount",0.f,false},{"RVK_Darkness",.35f,false},{"RVK_Exposure",1.f,false},
    {"RVK_Knee",.8f,false},{"RVK_VividTone",0,true}
};
inline float Strength(float mode,float power) {
    return mode>.5f && std::isfinite(power) ? std::clamp(power,0.f,1.f):0.f;
}
inline float Effective(const char* key,float saved,float mode,float power) {
    const float strength=Strength(mode,power);
    if(strength<=0.f)return saved;
    for(const auto& entry:kOverrides)if(std::strcmp(key,entry.key)==0)
        return entry.discrete ? entry.target:saved+(entry.target-saved)*strength;
    return saved;
}
inline bool Urban(uint32_t zone) {return zone==705 || zone==710 || areas::For(zone)==areas::Biome::City;}
inline float AreaWeight(uint32_t zone,bool indoors) {
    if(!zone)return 0.f;
    if(indoors)return 0.f; // preserve the authored interior light and material balance
    if(Urban(zone))return 1.f; // Trade and ICC verified by retail captures.
    switch(areas::For(zone)) {
    case areas::Biome::City:return 1.f;
    case areas::Biome::Snow:case areas::Biome::Volcanic:return .28f;
    case areas::Biome::Spirit:case areas::Biome::Ash:return .35f;
    default:return .55f;
    }
}
inline float GradeWeight(float mode,float power,uint32_t zone,bool indoors,bool login) {
    return login ? 0.f:Strength(mode,power)*AreaWeight(zone,indoors);
}
// Stable reflection response, using existing reflection masks. Do not revive
// the old, disabled animated wet-ground/probe path. Dry wilderness stays dry.
inline float WetWeight(uint32_t zone,bool indoors,float recentWet,float rain) {
    if(indoors || !zone)return 0.f;
    if(!std::isfinite(recentWet))recentWet=0.f;
    if(!std::isfinite(rain))rain=0.f;
    const float moisture=std::clamp(std::max(recentWet,rain),0.f,1.f);
    const auto biome=areas::For(zone);
    if(biome==areas::Biome::Snow || biome==areas::Biome::Volcanic || biome==areas::Biome::Ash)return 0.f;
    return Urban(zone) ? .32f+.68f*moisture:.88f*moisture;
}
inline areas::HazeProfile Haze(uint32_t zone,float rain,float mode,float power,bool indoors,float night) {
    auto p=areas::DistanceHaze(zone,rain);
    const float k=!indoors && Urban(zone) ? Strength(mode,power):0.f;
    p.clear*=1.f-.45f*k;p.reach*=1.f-.18f*k;p.height*=1.f-.30f*k;p.density*=1.f+.20f*k;
    const float tint[3]={.98f-.14f*night,1.02f,1.07f};
    for(int i=0;i<3;++i)p.tint[i]+=(tint[i]-p.tint[i])*k;
    return p;
}
}
