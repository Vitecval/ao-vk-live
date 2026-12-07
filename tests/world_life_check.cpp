#include "rvk/world_life.h"
#include "rvk/ambient_policy.h"
#include <cassert>
#include <cstdio>
#include <iterator>

struct Fixture { uint64_t geo;uint32_t texture,kind;float point[3]; };
constexpr Fixture fixtures[]={
#include "rvk/world_life_catalog.inc"
};

int main()
{
    using namespace rvk::life;
    // A machine left running for weeks must still animate at 120 Hz, and
    // crossing the old 4096-second wrap must not teleport any particle path.
    double epoch=-1.;const double uptime=2131711.609;
    const float first=float(rvk::ambient::Clock(uptime,epoch));
    for(int i=1;i<=120;++i) {
        const float now=float(rvk::ambient::Clock(uptime+double(i)/120.,epoch));
        const float before=float(rvk::ambient::Clock(uptime+double(i-1)/120.,epoch));
        assert(now>before && std::fabs((now-before)-1.f/120.f)<.0005f);
    }
    assert(std::fabs(float(rvk::ambient::Clock(uptime+1.,epoch))-first-1.f)<.0005f);
    epoch=-1.;rvk::ambient::Clock(4095.99,epoch);
    assert(std::fabs(rvk::ambient::Clock(4096.01,epoch)-4096.01)<1e-6);
    unsigned faulty=0;
    for(uint32_t site=0;site<4096;++site) {
        const float reference=LampGain(site,91.25);assert(reference==LampGain(site,91.25));
        float lo=2,hi=0;
        for(int t=0;t<960;++t){const float value=LampGain(site,t);assert(std::isfinite(value)&&value>=.29f&&value<=1.061f);lo=std::min(lo,value);hi=std::max(hi,value);}
        if(hi-lo>.2f)++faulty;
    }
    assert(faulty>120 && faulty<300); // a sparse minority, not every street pulsing
    for(uint32_t site=0;site<128;++site)for(int i=0;i<72000;++i)
        assert(std::fabs(LampGain(site,double(i+1)/120.)-LampGain(site,double(i)/120.))<.009f);
    float wet=0,puddles=0;AccumulateRain(0,1,wet,puddles);assert(wet==0&&puddles==0);
    for(int i=0;i<120;++i)AccumulateRain(.25f,1,wet,puddles);
    assert(wet>.69f && wet<.71f && puddles>.28f && puddles<.29f);
    float fineWet=0,finePuddles=0;
    for(int i=0;i<3600;++i)AccumulateRain(1.f/120.f,1,fineWet,finePuddles);
    assert(std::fabs(wet-fineWet)<.001f&&std::fabs(puddles-finePuddles)<.001f);
    const float before=puddles;
    for(int i=0;i<240;++i)AccumulateRain(.25f,0,wet,puddles);
    assert(puddles>before*.9f && DripAmount(wet,0)>.1f); // lingering after a storm
    for(int i=0;i<24000;++i)AccumulateRain(.25f,0,wet,puddles);
    assert(wet==0&&puddles==0&&DripAmount(wet,0)==0);
    unsigned kinds[5]{};uint64_t last=0;
    for(const auto& fixture:fixtures){
        assert(fixture.geo>=last&&fixture.texture&&fixture.kind<5);last=fixture.geo;++kinds[fixture.kind];
        for(float p:fixture.point)assert(std::isfinite(p)&&std::fabs(p)<10000);
    }
    assert(kinds[0]>100&&kinds[1]>=5&&kinds[2]>=4&&kinds[3]>=10&&kinds[4]>=20);
    std::printf("World life: %u sparse faulty sites / 4096; smooth lamp changes; gradual rain and drying; %zu typed fixture attachments passed\n",faulty,std::size(fixtures));
}
