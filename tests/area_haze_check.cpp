#ifdef NDEBUG
#undef NDEBUG
#endif
#include "area_haze.h"
#include "area_fog.h"
#include "environment_materials.h"
#include <cassert>
#include <limits>
#include <cstdio>
int main(){
    using namespace rvk::areas;
    const auto snow=DistanceHaze(4006),ash=DistanceHaze(4005),city=DistanceHaze(655),forest=DistanceHaze(4310);
    assert(snow.clear==70 && snow.reach==260 && snow.tint[2]>snow.tint[0]);
    assert(ash.clear==65 && ash.reach==245 && ash.tint[0]>ash.tint[2]);
    assert(city.density<snow.density && forest.tint[1]>forest.tint[0]);
    for(uint32_t zone:{0u,655u,566u,4310u,4312u,4005u,4006u,565u,556u,4880u,386u,4328u,99999u}){
        const auto dry=DistanceHaze(zone),wet=DistanceHaze(zone,1.f),invalid=DistanceHaze(zone,std::numeric_limits<float>::quiet_NaN());
        assert(dry.clear>=60 && dry.clear<=110 && dry.reach>dry.clear+100 && dry.reach<=360);
        assert(wet.clear<=dry.clear && wet.reach<dry.reach && wet.density>dry.density);
        assert(invalid.clear==dry.clear && invalid.density==dry.density);
        for(float c:dry.tint)assert(std::isfinite(c) && c>.5f && c<1.3f);
    }
    assert(HazeEnabled(4006,false,false,true,.6f));
    assert(!HazeEnabled(0,false,false,true,.6f));
    assert(!HazeEnabled(4006,true,false,true,.6f));
    assert(!HazeEnabled(4006,false,true,true,.6f));
    assert(!HazeEnabled(4006,false,false,false,.6f));
    assert(!HazeEnabled(4006,false,false,true,0.f));
    assert(!HazeEnabled(4006,false,false,true,std::numeric_limits<float>::infinity()));
    const auto noon=AtmosphericFog(4310,.8f,1,0,0,0),dawn=AtmosphericFog(4310,.03f,1,0,0,0);
    const auto night=AtmosphericFog(4310,-.5f,0,0,0,0),rain=AtmosphericFog(4310,.8f,1,.8f,.8f,1);
    assert(dawn.density>noon.density*4 && dawn.banks>noon.banks);
    assert(rain.density>noon.density && rain.height>noon.height);
    assert(night.tint[2]/night.tint[0]>noon.tint[2]/noon.tint[0]);
    assert(AtmosphericFog(4006,.8f,1,0,0,0).density>noon.density*3);
    assert(AtmosphericFog(655,.03f,1,0,0,0).density<dawn.density);
    for(uint32_t zone:{655u,4310u,4312u,4005u,4006u,565u,556u,4880u,386u,4328u,99999u}){
        auto previous=AtmosphericFog(zone,-1.f,1,.5f,.5f,.5f);
        for(int step=1;step<=2000;++step){
            const auto fog=AtmosphericFog(zone,-1.f+.001f*step,1,.5f,.5f,.5f);
            assert(std::isfinite(fog.density) && fog.density>0 && fog.density<.02f && fog.height>0 && fog.clear>=16);
            assert(std::abs(fog.density-previous.density)<.0001f);
            assert(std::abs(fog.tint[0]-previous.tint[0])<.02f);previous=fog;
        }
    }
    const auto invalid=AtmosphericFog(4006,std::numeric_limits<float>::quiet_NaN(),1,0,0,0);
    assert(std::isfinite(invalid.density));
    assert(AtmosphereExposure(.8f,1,0)==1.f && AtmosphereExposure(.05f,1,0)<1.f);
    assert(AtmosphereExposure(-.5f,1,0)>1.f && AtmosphereExposure(.05f,1,0)>.85f);
    assert(MoonPhaseLight(-1.f)==1.f && MoonPhaseLight(1.f)==.35f);
    assert(rvk::environment::HolographicSign(1010004,297746));
    assert(!rvk::environment::HolographicSign(1010004,117690));
    assert(!rvk::environment::HolographicSign(1010006,297746));
    std::puts("Continuous daylight, dawn/night, rain and biome fog profiles passed.");
    std::puts("Playfield palettes, close/middle distance ranges, wet-weather adaptation and indoor/login/disabled guards passed.");
}
