// Five immutable terrain masters; original tiles supply palette and boundaries.
#include "internal.h"
#include "material_maps.h"
#include <cstring>
namespace rvk {
namespace {
#include "shared-grass.png.inc"
#include "shared-dirt.png.inc"
#include "shared-gravel.png.inc"
#include "shared-sand.png.inc"
#include "shared-rock.png.inc"
#include "shared-hd-grass.png.inc"
#include "shared-hd-dirt.png.inc"
#include "shared-hd-gravel.png.inc"
#include "shared-hd-sand.png.inc"
#include "shared-hd-rock.png.inc"
#include "shared-hd-snow.png.inc"
}
struct Device::SharedTerrainMaps {
    maps::MipChain albedo[6];
    std::string error;
};
std::shared_ptr<Device::SharedTerrainMaps> Device::DecodeSharedTerrain(bool hd)
{
    std::shared_ptr<SharedTerrainMaps> out;
    try {
        out=std::make_shared<SharedTerrainMaps>();
        const uint8_t* data[]={kSharedGrass,kSharedDirt,kSharedGravel,kSharedSand,kSharedRock,kHdSnow};
        const size_t sizes[]={sizeof(kSharedGrass),sizeof(kSharedDirt),sizeof(kSharedGravel),sizeof(kSharedSand),sizeof(kSharedRock),sizeof(kHdSnow)};
        const uint8_t* hdData[]={kHdGrass,kHdDirt,kHdGravel,kHdSand,kHdRock,kHdSnow};
        const size_t hdSizes[]={sizeof(kHdGrass),sizeof(kHdDirt),sizeof(kHdGravel),sizeof(kHdSand),sizeof(kHdRock),sizeof(kHdSnow)};
        for (unsigned i=0;i<6;++i) {
            maps::Image image;
            if (!maps::LoadImageFromMemory(hd ? hdData[i]:data[i],hd ? hdSizes[i]:sizes[i],&image,&out->error)) return out;
            maps::MakeAlbedoChain(image,&out->albedo[i]);
        }
    } catch (const std::bad_alloc&) {return nullptr;}
    return out;
}
void Device::PollSharedTerrain()
{
    if (m_native.on || m_sharedTerrain<=0 || !m_skyPlayfield) return;
    auto poll=[this](SharedTerrain& state,bool hd) {
    if(state.uploaded==6 || m_frameClock<state.retryAt)return;
    if (!state.decoded && !state.pending.valid()) {
        MEMORYSTATUSEX memory{}; memory.dwLength=sizeof(memory);
        if (GlobalMemoryStatusEx(&memory) && memory.ullAvailVirtual < (384ull<<20)) {
            state.retryAt=m_frameClock+5.;
            return;
        }
        try {state.pending=std::async(std::launch::async,DecodeSharedTerrain,hd);}
        catch (const std::exception&) {
            state.retryAt=m_frameClock+10.;
            Log("shared terrain: worker unavailable; retrying");
        }
        return;
    }
    auto& pending=state.pending;
    if(!state.decoded) {
        if (!pending.valid() || pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        try {state.decoded=pending.get();} catch (const std::exception&) {}
    }
    auto maps=state.decoded;
    if (!maps || !maps->error.empty()) {
        Log("shared terrain: %s; retrying",maps ? maps->error.c_str() : "insufficient memory");
        state.decoded.reset();
        state.retryAt=m_frameClock+10.;
        return;
    }
    const unsigned stop=hd ? std::min(state.uploaded+1u,6u):6u;
    for (unsigned i=state.uploaded;i<stop;++i) {
        state.images[i]=maps::Upload(*this,maps->albedo[i]);
        if (!state.images[i]) {
            state.retryAt=m_frameClock+5.;
            Log("shared terrain: upload unavailable; retrying at material %u",i);
            return;
        }
        const uint32_t mean=maps->albedo[i].levels.back()[0];
        for (unsigned c=0;c<3;++c) state.means[i][c]=float(mean>>(16-8*c)&255u)/255.0f;
        ++state.uploaded;
    }
    if(state.uploaded<6)return;
    state.decoded.reset();
    m_frameLightsDirty=true;
    Log("shared terrain: six %s master materials uploaded, including snow; original tile transitions retained",hd ? "full-HD albedo":"detail");
    };
    poll(m_sharedGround,false);
    if(m_hdGroundMode>.5f && SharedGroundPlus())poll(m_hdGroundState,true);
}
void Device::FillSharedTerrainLights(detail::FrameLights* fl)
{
    std::memset(fl->sharedGround,0,sizeof(fl->sharedGround));
    std::memset(fl->sharedGroundConfig,0,sizeof(fl->sharedGroundConfig));
    std::memset(fl->hdGround,0,sizeof(fl->hdGround));
    std::memset(fl->hdGroundConfig,0,sizeof(fl->hdGroundConfig));
    std::memset(fl->nativeHeight,0,sizeof(fl->nativeHeight));
    fl->snow[0]=std::clamp(m_snowPowder,0.f,1.f);
    fl->snow[1]=std::clamp(m_snowPrints,0.f,1.f);
    fl->snow[2]=m_native.hasSnow ? 1.f:0.f;fl->snow[3]=2.5f;
    if(SharedGroundPlus() && m_native.heights && m_native.ground) {
        uint32_t slot=BindlessImage(m_native.heights)+1;
        std::memcpy(&fl->nativeHeight[0],&slot,4);
        fl->nativeHeight[1]=1.f/m_native.ground->cellX;
        fl->nativeHeight[2]=1.f/m_native.ground->cellZ;fl->nativeHeight[3]=std::clamp(m_cliffJoin,0.f,1.f);
        if (m_native.gradients && m_native.gradients->m_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            const uint32_t gradientSlot = BindlessImage(m_native.gradients) + 1;
            std::memcpy(&fl->hdGroundConfig[2], &gradientSlot, sizeof(gradientSlot));
        }
    }
    // Independent of master-texture upload readiness: no temporary native
    // sun/AO darkening while the five shared maps are still decoding.
    fl->sharedGroundConfig[3]=SharedGroundPlus() ? 1.0f : 0.0f;
    if (m_native.ground) {
        fl->nativeHeight[1]=1.f/m_native.ground->cellX;
        fl->nativeHeight[2]=1.f/m_native.ground->cellZ;
    }
    if (m_native.on || m_sharedTerrain<=0 || !m_skyPlayfield) return;
    for (Texture* t:m_sharedGround.images) if (!t) return;
    const uint32_t snowSlot=BindlessImage(m_sharedGround.images[5])+1;
    std::memcpy(&fl->hdGround[5][0],&snowSlot,4);
    for(unsigned c=0;c<3;++c)fl->hdGround[5][c+1]=m_sharedGround.means[5][c];
    for (unsigned i=0;i<5;++i) {
        const uint32_t slot=BindlessImage(m_sharedGround.images[i])+1;
        std::memcpy(&fl->sharedGround[i][0],&slot,sizeof(slot));
        for (unsigned c=0;c<3;++c) fl->sharedGround[i][c+1]=m_sharedGround.means[i][c];
    }
    fl->sharedGroundConfig[0]=std::clamp(m_sharedTerrain,0.0f,1.0f);
    fl->sharedGroundConfig[1]=0.25f;
    fl->sharedGroundConfig[2]=0.0f;
    if(m_hdGroundMode>.5f && SharedGroundPlus()) {
        for(Texture* t:m_hdGroundState.images)if(!t)return;
        for(unsigned i=0;i<6;++i) {
            const uint32_t slot=BindlessImage(m_hdGroundState.images[i])+1;
            std::memcpy(&fl->hdGround[i][0],&slot,sizeof(slot));
            for(unsigned c=0;c<3;++c)fl->hdGround[i][c+1]=m_hdGroundState.means[i][c];
        }
        fl->hdGroundConfig[0]=1.f;fl->hdGroundConfig[1]=.25f;
    }
}
} // namespace rvk
