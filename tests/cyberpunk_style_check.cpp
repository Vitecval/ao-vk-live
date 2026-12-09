#include "../rvk/cyberpunk_style.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <limits>
int main(){
    using namespace rvk::cyberpunk;
    for(const auto& entry:kOverrides){
        assert(Effective(entry.key,.37f,0,1)==.37f);
        assert(Effective(entry.key,.37f,1,0)==.37f);
        assert(std::fabs(Effective(entry.key,.37f,1,1)-entry.target)<1e-5f);
    }
    for(const char* key:{"RVK_PtShadows","RVK_RenderScale","RVK_GrassDist","RVK_RockGeometry",
        "RVK_WeatherMode","RVK_TimeOfDay","RVK_ModernTex","RVK_ReworkSound","RVK_FrameGen"})
        assert(Effective(key,.37f,1,1)==.37f);
    assert(GradeWeight(1,1,705,false,false)>GradeWeight(1,1,4320,false,false));
    assert(GradeWeight(1,1,705,false,true)==0 && GradeWeight(1,1,0,false,false)==0);
    assert(GradeWeight(0,1,705,false,false)==0 && GradeWeight(1,0,705,false,false)==0);
    assert(WetWeight(4310,false,0,0)==0 && WetWeight(705,false,0,0)>.3f && WetWeight(705,false,0,0)<.4f);
    assert(WetWeight(705,false,1,1)>WetWeight(705,false,.2f,0));
    assert(WetWeight(4320,false,1,1)==0 && WetWeight(4605,false,1,1)==0 && WetWeight(705,true,1,1)==0);
    assert(Strength(1,std::numeric_limits<float>::quiet_NaN())==0);
    assert(Urban(710) && AreaWeight(710,false)==1.f && !Urban(4320));
    assert(GradeWeight(1,1,655,true,false)==0 && AreaWeight(710,true)==0);
    auto before=rvk::areas::DistanceHaze(710,0),after=Haze(710,0,1,1,false,1);
    assert(after.clear<before.clear && after.reach<before.reach);
    assert(Haze(4320,0,1,1,false,1).clear==rvk::areas::DistanceHaze(4320,0).clear);
    std::puts("Cyberpunk profile: reversible effects, quality/weather/audio preserved, regional grading and stable wet reflection policy passed.");
}
