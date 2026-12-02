#ifdef NDEBUG
#undef NDEBUG
#endif
#include "internal.h"
#include <cassert>
#include <cstdio>

namespace rvk {
struct PlayfieldContextCheck {
    static void Seed(Device& d) {
        d.m_casterCache.try_emplace(1);
        d.m_casterStreaks.try_emplace(2);
        d.m_casterMotion.try_emplace(3);
        d.m_lightsPrev.push_back({});d.m_lightsCur.push_back({});
        d.m_shadowItems.push_back({});d.m_shadowOrder.push_back(0);
        d.m_shadowOrderBox.resize(6);d.m_shadowOrderCached.push_back(1);
        d.m_animatedItems.push_back(0);
        d.m_shadowValid=true;d.m_cascadeCount=2;
        d.m_pointShadowCount=1;d.m_pointShadowLights[0].range=40;
        d.m_pointShadowLights[0].casters=123;
        d.m_daylight=1;d.m_sunLightClock=100;d.m_sunLuminance=1;
        d.m_prevViewProjValid=true;d.m_vividHistoryValid=true;
    }
    static void Empty(const Device& d) {
        assert(d.m_casterCache.empty() && d.m_casterStreaks.empty() && d.m_casterMotion.empty());
        assert(d.m_lightsPrev.empty() && d.m_lightsCur.empty());
        assert(d.m_shadowItems.empty() && d.m_shadowOrder.empty() && d.m_animatedItems.empty());
        assert(d.m_shadowOrderBox.empty() && d.m_shadowOrderCached.empty());
        assert(!d.m_shadowValid && !d.m_cascadeCount && !d.m_pointShadowCount);
        assert(d.m_pointShadowLights[0].range==0 && d.m_pointShadowLights[0].casters==0);
        assert(d.m_daylight==0 && d.m_sunLightClock<0 && d.m_sunLuminance==0);
        assert(!d.m_prevViewProjValid && !d.m_vividHistoryValid);
    }
    static void Run() {
        Device d;d.SetSkyPlayfield(650,1);Seed(d);
        // Normal heartbeats cannot discard a current scene's shadows/history.
        d.SetSkyPlayfield(650,1);
        assert(d.m_casterCache.size()==1 && d.m_lightsPrev.size()==1 && d.m_prevViewProjValid);
        // A new instance with the SAME asset ID must discard the former scene.
        d.SetSkyPlayfield(650,2);Empty(d);
        // Resource changes and null/loading transitions also invalidate state.
        Seed(d);d.SetSkyPlayfield(651,2);Empty(d);
        Seed(d);d.SetSkyPlayfield(0,3);Empty(d);
        Seed(d);d.SetSkyPlayfield(651,4);Empty(d);
        // Repeated instanced missions cannot accumulate old retained geometry.
        for(uint64_t generation=5;generation<105;++generation){
            Seed(d);d.SetSkyPlayfield(651,generation);Empty(d);
        }
        // Standalone/offline callers retain the original one-argument contract.
        d.SetSkyPlayfield(650);Seed(d);d.SetSkyPlayfield(650);
        assert(d.m_casterCache.size()==1);
        d.SetSkyPlayfield(651);Empty(d);
    }
};
}
int main(){rvk::PlayfieldContextCheck::Run();std::puts("Playfield lifetime: same-ID instances clear retained casters, lamps, cube identities, daylight and temporal history; steady scenes retain them.");}
