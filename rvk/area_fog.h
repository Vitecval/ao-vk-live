#pragma once
#include "area_profiles.h"
#include <algorithm>
#include <cmath>

namespace rvk::areas {
struct FogProfile {float density,height,clear,banks,tint[3];};
inline float FogRamp(float a,float b,float x) {
    const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);
}
inline float AtmosphereExposure(float sunUp,float rising,float overcast) {
    if(!std::isfinite(sunUp))return 1.f;
    if(!std::isfinite(rising))rising=1.f;
    if(!std::isfinite(overcast))overcast=0.f;
    const float dawn=FogRamp(-.10f,.01f,sunUp)*(1.f-FogRamp(.13f,.40f,sunUp));
    const float night=1.f-FogRamp(-.22f,.02f,sunUp);
    const float stops=-.18f*dawn*(.7f+.3f*std::clamp(rising,0.f,1.f))+.04f*night+
        .015f*std::clamp(overcast,0.f,1.f);
    return std::exp2(stops);
}
inline float MoonPhaseLight(float sunMoonCosine) {
    return .35f+.65f*.5f*(1.f-std::clamp(sunMoonCosine,-1.f,1.f));
}
// Authored climate, modulated continuously by the actual sun and weather.
// Density is extinction per metre; height is relative to measured local ground.
inline FogProfile AtmosphericFog(uint32_t zone,float sunUp,float rising,float rain,float recentWet,float cloud) {
    auto finite=[](float x,float fallback=0.f){return std::isfinite(x)?x:fallback;};
    sunUp=std::clamp(finite(sunUp,1),-1.f,1.f);
    rain=std::clamp(finite(rain),0.f,1.f);recentWet=std::clamp(finite(recentWet),0.f,1.f);
    cloud=std::clamp(finite(cloud),0.f,1.f);rising=std::clamp(finite(rising,1),0.f,1.f);
    float moisture=1.f,base=.00018f,height=28.f;
    FogProfile p{0,0,20,0,{.88f,1.f,1.08f}};
    const auto biome=For(zone);
    switch(biome){
    case Biome::City:moisture=.32f;base=.00006f;height=35;p.clear=30;break;
    case Biome::Forest:p.tint[0]=.86f;p.tint[1]=1.03f;p.tint[2]=.98f;break;
    case Biome::Marsh:moisture=1.5f;base=.00045f;height=22;p.clear=16;p.tint[0]=.85f;p.tint[1]=1.04f;p.tint[2]=.94f;break;
    case Biome::Coast:moisture=1.15f;height=35;p.tint[0]=.82f;p.tint[1]=1.01f;p.tint[2]=1.15f;break;
    case Biome::Snow:moisture=1.2f;base=.0009f;height=50;p.clear=16;p.tint[0]=.83f;p.tint[1]=1.01f;p.tint[2]=1.22f;break;
    case Biome::Desert:moisture=.22f;base=.00022f;height=45;p.clear=30;p.tint[0]=1.16f;p.tint[1]=1.01f;p.tint[2]=.81f;break;
    case Biome::Volcanic:moisture=.10f;base=.0010f;height=65;p.clear=24;p.tint[0]=1.24f;p.tint[1]=.94f;p.tint[2]=.70f;break;
    case Biome::Spirit:moisture=1.25f;base=.0005f;height=40;p.clear=18;p.tint[0]=.96f;p.tint[1]=.88f;p.tint[2]=1.22f;break;
    case Biome::Ash:moisture=.45f;base=.00065f;height=55;p.clear=24;p.tint[0]=1.02f;p.tint[1]=.93f;p.tint[2]=1.10f;break;
    case Biome::Alien:moisture=.4f;base=.00015f;p.tint[0]=.85f;p.tint[1]=1.12f;p.tint[2]=.97f;break;
    default:break;
    }
    const float night=1.f-FogRamp(-.22f,.02f,sunUp);
    const float dawn=FogRamp(-.18f,-.04f,sunUp)*(1.f-FogRamp(.12f,.45f,sunUp))*(.55f+.45f*rising);
    const float wet=std::max(rain,recentWet*.65f);
    p.density=base+moisture*(.0018f*dawn+.00065f*night+.0015f*rain+.0006f*recentWet+.0002f*cloud);
    p.height=height+12.f*night+20.f*wet+15.f*dawn;
    p.banks=moisture*(.0014f*dawn+.0009f*night+.0018f*wet);
    // Moonlit mist keeps the cold, otherworldly tone; Inferno remains smoky amber.
    const float cool=night*(biome==Biome::Volcanic?.12f:.72f);
    const float moon[3]={.48f,.72f,1.40f};
    const float warm=.28f*FogRamp(-.01f,.08f,sunUp)*(1.f-FogRamp(.18f,.42f,sunUp));
    const float sunrise[3]={1.20f,1.f,.77f};
    for(int i=0;i<3;++i){p.tint[i]+=cool*(moon[i]-p.tint[i]);p.tint[i]*=1.f+warm*(sunrise[i]-1.f);}
    return p;
}
}
