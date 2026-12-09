#pragma once
#include "area_profiles.h"
#include <algorithm>
#include <cmath>

namespace rvk::areas {
inline bool HazeEnabled(uint32_t playfield,bool indoors,bool login,bool perspective,float strength) {
    return playfield && !indoors && !login && perspective && std::isfinite(strength) && strength>0.f;
}
struct HazeProfile {float clear,reach,height,density,tint[3];};
inline HazeProfile DistanceHaze(uint32_t playfield,float rain=0.f) {
    HazeProfile p{90,320,140,.9f,{.94f,1.f,1.08f}};
    switch(For(playfield)) {
    case Biome::City:p={105,340,150,.78f,{.95f,1.f,1.04f}};break;
    case Biome::Forest:p={85,300,100,1.f,{.92f,1.01f,.98f}};break;
    case Biome::Desert:p={105,360,140,.95f,{1.09f,1.f,.84f}};break;
    case Biome::Coast:p={80,290,120,1.f,{.89f,1.f,1.10f}};break;
    case Biome::Marsh:p={65,240,75,1.1f,{.94f,1.02f,.91f}};break;
    case Biome::Spirit:p={75,270,110,1.05f,{.94f,.94f,1.12f}};break;
    case Biome::Snow:p={70,260,110,1.2f,{.93f,1.01f,1.12f}};break;
    case Biome::Volcanic:p={65,245,95,1.08f,{1.12f,.98f,.84f}};break;
    case Biome::Ash:p={80,280,110,1.f,{1.02f,.97f,1.08f}};break;
    case Biome::Alien:p={90,300,120,.9f,{.94f,1.04f,.97f}};break;
    default:break;
    }
    // Authored local differences, including a clearer ICC and dense wetlands.
    if(playfield==655){p.clear=100;p.reach=350;p.density=.72f;}
    if(playfield==4312){p.clear=60;p.reach=230;}
    const float wet=std::isfinite(rain)?std::clamp(rain,0.f,1.f):0.f;
    p.clear*=1.f-.08f*wet;p.reach*=1.f-.16f*wet;p.density*=1.f+.18f*wet;
    return p;
}
}
