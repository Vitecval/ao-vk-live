// Enhancement: the weather (RVK_WeatherOn). The game's precipitation - VisualRain_t (DisplaySystem): a few hundred
// lines in a 15-unit box round the camera, moved each frame by VisualRain_t::process - is hidden by the proxy, which
// hands over what the game asked for instead (SetWeather: how hard, the wind, the drops' colour, fall speed and
// opacity). rvk draws its own rain from that, after the scene (EndScene): streaks in a box round the camera, each
// drop's place a function of its index and the time alone (rain.vert), lit by the sun and the lamps near.
//
// The game's rain weather (Gamecode) calls process with its intensity cubed x 0.45 and the drops' opacity x 0.7;
// another weather object (the storms) passes its intensity as it is. Either way the cube root of value / 0.45 is the
// weather's own 0..1 (clamped).
#include "internal.h"
#include "weather_options.h"
#include "area_profiles.h"
#include "ambient_policy.h"
#include "world_life.h"
#include "underwater_policy.h"
#include "surface_attachment.h"
#include "ship_shadow_policy.h"
#include "cyberpunk_style.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace rvk {

using namespace vk;
using namespace detail;

namespace {
const uint32_t kAmbientVertSpirv[] = {
#include "ambient.vert.inc"
};
const uint32_t kAmbientFragSpirv[] = {
#include "ambient.frag.inc"
};

const uint32_t kRainVertSpirv[] = {
#include "rain.vert.inc"
};
const uint32_t kRainFragSpirv[] = {
#include "rain.frag.inc"
};
const uint32_t kRainNearFragSpirv[] = {        // (the near rain's layer: its one target)
#include "rain_near.frag.inc"
};
const uint32_t kSplashVertSpirv[] = {
#include "splash.vert.inc"
};
const uint32_t kSplashFragSpirv[] = {
#include "splash.frag.inc"
};
const uint32_t kDebrisVertSpirv[] = {
#include "debris.vert.inc"
};
const uint32_t kDebrisFragSpirv[] = {
#include "debris.frag.inc"
};
constexpr uint32_t kDebrisMax = 900;            // a full storm's bits round the camera (RVK_StormDebris 1): of them
constexpr uint32_t kDebrisTrees = 700;          // ... torn from trees (drawn only where there are), the rest lying about
const uint32_t kBoltVertSpirv[] = {
#include "bolt.vert.inc"
};
const uint32_t kBoltFragSpirv[] = {
#include "bolt.frag.inc"
};
constexpr uint32_t kBoltMaxSegments = 256;      // (bolt.vert's block)
constexpr float kFlashLight[3] = {0.75f, 0.82f, 1.0f};   // its light on the land at a stroke's peak (x RVK_Lightning)
constexpr double kFlashSeconds = 1.5;                    // how long a strike lights anything

// 0 at a, 1 at b, smooth between.
float SkyStep(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float StrikeHash(uint32_t seed, uint32_t salt)
{
    uint32_t x = seed * 0x9E3779B9u + salt * 0x85EBCA6Bu;
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    return float(x & 0xFFFFFF) / float(0x1000000);
}

// A strike's light t seconds in (0 .. ~1): its strokes, each gone in a few frames, and the afterglow.
float FlashEnvelope(double t, uint32_t seed)
{
    if (t < 0.0 || t > kFlashSeconds)
        return 0.0f;
    const float times[3] = {0.0f, 0.07f + 0.06f * StrikeHash(seed, 1), 0.19f + 0.12f * StrikeHash(seed, 2)};
    const float amps[3] = {1.0f, 0.55f + 0.35f * StrikeHash(seed, 3), StrikeHash(seed, 4) > 0.4f ? 0.45f : 0.0f};
    float f = 0.12f * std::exp(-float(t) / 0.4f);
    for (int k = 0; k < 3; ++k)
        if (t >= times[k])
            f += amps[k] * std::exp(-(float(t) - times[k]) / 0.045f);
    return std::min(f, 1.2f);
}

// The per-draw block (rain.vert / rain.frag RainFrame, std140).
struct RainFrame {
    d3d::Matrix viewProj, prevViewProj, view;
    float camera[4];                             // xyz: the eye; w: 1 = the TAA's jitter
    float time[4];                               // x: the rain's clock (s); y: last frame's; z: how hard (0..1); w: drops
    float fall[4];                               // xyz: the drops' velocity (world, units / s); w: the box's half size
    float colour[4];                             // rgb: the drops' tint (the game's); w: their opacity
    float ambient[4];                            // rgb: the terrain's ambient light
    float fogColour[4];                          // rgb; w: 1 = fog on
    float fogParams[4];                          // start, end, density, table mode
    float viewport[4];                           // width, height, 1 / width, 1 / height
    float proj[4];                               // D3D projection m[2][2], m[3][2], m[0][0], m[1][1]
    float drift[4];                              // xyz: how far the rain has moved (world, wrapped); w: the gust fronts'
                                                 // extra lean (units / s at a front's peak)
    float curtains[4];                           // x: the rain gathered into curtains along the gust fronts (0 .. 1);
                                                 // y: seconds of the fall a streak shows; z: 1 = the drops' motion
                                                 // only (their look: the rain layer, drawn after)
};

constexpr uint32_t kRainMaxDrops = 48000;       // at full rain, RVK_RainAmount 1 (the user: more rain; the near box's
                                                 // drops now thinning out gradually from the eye)
constexpr float kRainBox = 16.0f;               // half size of the box round the camera (units)
constexpr float kGameRainMax = 0.45f;           // the game's rain weather: process(intensity^3 x this)
constexpr float kGameRainFrom = 0.25f;          // ... intensity where its rain shows (rain from 0 here)
constexpr uint32_t kSplashMax = 2500;           // splash slots at full rain (splash.vert: most find no surface)

void ArgbTo4(uint32_t c, float out[4])
{
    out[0] = ((c >> 16) & 0xFF) / 255.0f;
    out[1] = ((c >> 8) & 0xFF) / 255.0f;
    out[2] = (c & 0xFF) / 255.0f;
    out[3] = (c >> 24) / 255.0f;
}

}  // namespace

void Device::SetWeather(const WeatherState& state)
{
    m_weatherGame = state;
    m_weatherGameTime = m_frameClock;
}

bool Device::CreateRainResources(std::string* error)
{
    DestroyRainResources();
    // One pushed set: 0 the block, 4 the frame lights, 1 the scene's depth (the splashes), 2 the cover map, 3 a bolt's
    // segments.
    VkDescriptorSetLayoutBinding b[5] = {};
    b[0].binding = 0;
    b[1].binding = 4;
    b[2].binding = 1;
    b[3].binding = 2;
    b[4].binding = 3;
    for (auto& x : b) {
        x.descriptorCount = 1;
        x.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        x.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    b[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    sl.bindingCount = 5;
    sl.pBindings = b;
    if (!Check(vkCreateDescriptorSetLayout(m_device, &sl, nullptr, &m_rainSetLayout), "vkCreateDescriptorSetLayout", error))
        return false;
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_rainSetLayout;
    if (!Check(vkCreatePipelineLayout(m_device, &pl, nullptr, &m_rainLayout), "vkCreatePipelineLayout", error))
        return false;
    auto module = [&](const uint32_t* code, size_t size, VkShaderModule* out) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = size;
        ci.pCode = code;
        return Check(vkCreateShaderModule(m_device, &ci, nullptr, out), "vkCreateShaderModule", error);
    };
    // depth: tested against the scene's depth (the streaks); without, the pass has no depth attachment at all (the
    // splashes read the depth instead).
    // targets: the scene's five (as the scene pass), or 1 - the rain layer alone (its outputs past the first dropped).
    auto make = [&](const uint32_t* vs, size_t vsSize, const uint32_t* fs, size_t fsSize, bool depth, VkPipeline* out,
                    uint32_t targets = 5, bool depthWrite = false) {
    VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE;
    bool ok = module(vs, vsSize, &vert) && module(fs, fsSize, &frag);
    if (ok) {
        VkPipelineShaderStageCreateInfo stages[2] = {
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr},
        };
        VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2;
        ds.pDynamicStates = dyn;
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo dss{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        dss.depthTestEnable = depth ? VK_TRUE : VK_FALSE;
        dss.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
        dss.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        // Premultiplied over every target alike (no independent blending): the shader gives the scene's colour its
        // light and the motion target the drops' motion (premultiplied too), the others nothing.
        VkPipelineColorBlendAttachmentState att[5] = {};
        for (auto& a : att) {
            a.colorWriteMask = 0xF;
            a.blendEnable = VK_TRUE;
            a.srcColorBlendFactor = a.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            a.dstColorBlendFactor = a.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            a.colorBlendOp = a.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = targets;
        cb.pAttachments = att;
        VkFormat colorFormats[5] = {GetFormatInfo(Format::RGBA16F).vk, GetFormatInfo(Format::RGBA16F).vk,
                                    GetFormatInfo(Format::RGBA8).vk, GetFormatInfo(Format::RGBA16F).vk,
                                    GetFormatInfo(Format::A8R8G8B8).vk};
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = targets;
        rendering.pColorAttachmentFormats = colorFormats;
        rendering.depthAttachmentFormat = depth ? kDepthFormat : VK_FORMAT_UNDEFINED;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.pNext = &rendering;
        ci.stageCount = 2;
        ci.pStages = stages;
        ci.pVertexInputState = &vi;
        ci.pInputAssemblyState = &ia;
        ci.pViewportState = &vp;
        ci.pRasterizationState = &rs;
        ci.pMultisampleState = &ms;
        ci.pDepthStencilState = &dss;
        ci.pColorBlendState = &cb;
        ci.pDynamicState = &ds;
        ci.layout = m_rainLayout;
        ok = Check(startup::GraphicsPipelines(m_device, m_pipelineCache, 1, &ci, nullptr, out),
                   "vkCreateGraphicsPipelines (rain)", error);
    }
    if (vert) vkDestroyShaderModule(m_device, vert, nullptr);
    if (frag) vkDestroyShaderModule(m_device, frag, nullptr);
    return ok;
    };
    if(!make(kAmbientVertSpirv, sizeof(kAmbientVertSpirv), kAmbientFragSpirv, sizeof(kAmbientFragSpirv), true, &m_ambientPipeline)) {
        Log("ambient life unavailable: optional pipeline creation failed");
        if(error)error->clear();
    }
    return make(kRainVertSpirv, sizeof(kRainVertSpirv), kRainFragSpirv, sizeof(kRainFragSpirv), true, &m_rainPipeline) &&
           make(kRainVertSpirv, sizeof(kRainVertSpirv), kRainNearFragSpirv, sizeof(kRainNearFragSpirv), true, &m_rainNearPipeline, 1) &&
           make(kBoltVertSpirv, sizeof(kBoltVertSpirv), kBoltFragSpirv, sizeof(kBoltFragSpirv), true, &m_boltPipeline, 1) &&
           make(kDebrisVertSpirv, sizeof(kDebrisVertSpirv), kDebrisFragSpirv, sizeof(kDebrisFragSpirv), true, &m_debrisPipeline, 5, true) &&
           make(kSplashVertSpirv, sizeof(kSplashVertSpirv), kSplashFragSpirv, sizeof(kSplashFragSpirv), false,
                &m_splashPipeline);
}

void Device::DestroyRainResources()
{
    if (m_ambientPipeline) { vkDestroyPipeline(m_device,m_ambientPipeline,nullptr); m_ambientPipeline=VK_NULL_HANDLE; }
    if (m_rainPipeline) { vkDestroyPipeline(m_device, m_rainPipeline, nullptr); m_rainPipeline = VK_NULL_HANDLE; }
    if (m_splashPipeline) { vkDestroyPipeline(m_device, m_splashPipeline, nullptr); m_splashPipeline = VK_NULL_HANDLE; }
    if (m_rainNearPipeline) { vkDestroyPipeline(m_device, m_rainNearPipeline, nullptr); m_rainNearPipeline = VK_NULL_HANDLE; }
    if (m_boltPipeline) { vkDestroyPipeline(m_device, m_boltPipeline, nullptr); m_boltPipeline = VK_NULL_HANDLE; }
    if (m_debrisPipeline) { vkDestroyPipeline(m_device, m_debrisPipeline, nullptr); m_debrisPipeline = VK_NULL_HANDLE; }
    if (m_rainLayout) { vkDestroyPipelineLayout(m_device, m_rainLayout, nullptr); m_rainLayout = VK_NULL_HANDLE; }
    if (m_rainSetLayout) { vkDestroyDescriptorSetLayout(m_device, m_rainSetLayout, nullptr); m_rainSetLayout = VK_NULL_HANDLE; }
}

// A storm's blown debris (RVK_StormDebris; debris.vert/frag): over the scene before the rain, written as surfaces are
// (depth, motion), so the haze and the storm's fog veil it by its own distance. A storm's - rain or sand - wind.
void Device::RenderDebris(VkCommandBuffer cmd)
{
    const double now = m_frameClock;
    const float dt = m_debrisClock < 0.0 ? 0.0f : float(std::clamp(now - m_debrisClock, 0.0, 0.25));
    m_debrisClock = now;
    const float storm = std::clamp(m_storm * std::max(m_windStormScale, 0.0f), 0.0f, 1.0f);
    // Its way so far along the wind (added up: a change of pace moves it on), as fast as the storm blows.
    const float speed = 2.0f + 7.0f * storm;
    const float vel[3] = {m_windDir[0] * speed, 0.0f, m_windDir[1] * speed};
    for (int i = 0; i < 3; ++i)
        m_debrisDrift[i] = std::fmod(m_debrisDrift[i] + double(vel[i]) * dt, 30000.0);
    m_debrisClockAll += dt;
    const uint32_t bits = uint32_t(float(kDebrisMax) * storm * std::clamp(m_stormDebris, 0.0f, 3.0f));
    if (!m_weatherParams.enable || storm < 0.08f || bits < 16 || !m_debrisPipeline || !m_scene || !m_hdr)
        return;
    const auto& vm = m_view.m;
    float eye[3];
    for (int i = 0; i < 3; ++i)
        eye[i] = -(vm[3][0] * vm[i][0] + vm[3][1] * vm[i][1] + vm[3][2] * vm[i][2]);
    RainFrame rf{};
    rf.viewProj = MulMatrix(m_view, m_proj);
    rf.prevViewProj = m_prevViewProjValid ? MulMatrix(m_prevView, m_prevProj) : rf.viewProj;
    rf.view = m_view;
    for (int i = 0; i < 3; ++i) rf.camera[i] = eye[i];
    rf.camera[3] = TaaActive() ? 1.0f : 0.0f;
    rf.time[0] = float(std::fmod(m_debrisClockAll, 3600.0));
    rf.time[1] = float(std::fmod(m_debrisClockAll - dt, 3600.0));
    rf.time[2] = storm;
    rf.time[3] = float(bits);
    for (int i = 0; i < 3; ++i) rf.fall[i] = vel[i];
    rf.fall[3] = 14.0f;                          // (the box's half size)
    for (int i = 0; i < 3; ++i) rf.drift[i] = float(m_debrisDrift[i]);
    float ground;
    rf.drift[3] = GroundAt(eye[0], eye[2], &ground, nullptr, nullptr) ? ground : eye[1] - 1.7f;
    rf.curtains[0] = storm;
    rf.curtains[1] = std::clamp(m_sand * 4.0f, 0.0f, 1.0f);   // (a sandstorm: no leaves lying about)
    rf.curtains[2] = float(bits * kDebrisTrees / kDebrisMax);
    if (m_terrainAmbient[3] > 0.5f)
        std::memcpy(rf.ambient, m_terrainAmbient, 16);
    else
        ArgbTo4(m_rs[d3d::RS_AMBIENT], rf.ambient);
    SceneFog(rf.fogColour, rf.fogParams);
    OurSkyFog(rf.fogColour);
    rf.viewport[0] = float(m_scene->m_width);
    rf.viewport[1] = float(m_scene->m_height);
    rf.viewport[2] = 1.0f / rf.viewport[0];
    rf.viewport[3] = 1.0f / rf.viewport[1];
    rf.proj[0] = m_proj.m[2][2];
    rf.proj[1] = m_proj.m[3][2];
    rf.proj[2] = m_proj.m[0][0];
    rf.proj[3] = m_proj.m[1][1];
    EnsureRingSpace(sizeof(RainFrame) + sizeof(FrameLights) + 1024);
    if (m_frameLightsDirty || m_frameLightsGeneration != m_ringGeneration)
        WriteFrameLights();
    void* cpu = nullptr;
    const VkDeviceSize offset = Allocate(sizeof(RainFrame), 256, &cpu);
    std::memcpy(cpu, &rf, sizeof(rf));
    Frame& f = m_frames[m_frameIndex];
    BeginRenderingOn(m_scene);
    const float sw = float(m_scene->m_width), sh = float(m_scene->m_height);
    VkViewport viewport{0.5f, sh + 0.5f, sw, -sh, 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {m_scene->m_width, m_scene->m_height}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_debrisPipeline);
    VkDescriptorBufferInfo blockInfo{f.ring, offset, sizeof(RainFrame)};
    VkDescriptorBufferInfo lightsInfo{f.ring, m_frameLightsOffset, sizeof(FrameLights)};
    const bool coverMap = m_rainCover && m_rainCover->m_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo coverInfo{m_pointSampler, coverMap ? m_rainCover->m_view : m_blackTexture->m_view,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[3] = {};
    for (int i = 0; i < 3; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    }
    writes[0].dstBinding = 0;
    writes[0].pBufferInfo = &blockInfo;
    writes[1].dstBinding = 4;
    writes[1].pBufferInfo = &lightsInfo;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].pImageInfo = &coverInfo;
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_rainLayout, 0, 3, writes);
    vkCmdDraw(cmd, bits * 6, 1, 0, 0);
    EndRendering();
    ProfileMark("storm debris");
}

// A bounded, optional population local to known outdoor terrain. Ground
// classification is shared with grass but it works with grass rendering off.
// No dynamic lights, simulation buffers, or extra shadow casters are allocated.
void Device::RenderAmbientMotes(VkCommandBuffer cmd)
{
    UpdateUnderwaterScene();
    const int requested=int(std::clamp(m_ambientStyle,0.f,7.f)+.5f);
    const int style=requested ? requested:areas::Ambient(m_skyPlayfield);
    const bool automatic=requested==0;
    const bool floating=requested>=3 || areas::Ambient(m_skyPlayfield)>=3;
    const bool indoorAllowed=requested>=3 || areas::For(m_skyPlayfield)==areas::Biome::Alien;
    if(m_ambientMotes<=0.f || m_ambientBright<=0.f || !m_ambientPipeline || !m_scene || !m_hdr ||
       !m_frameEyeValid || !m_skyPlayfield || (m_indoors && !indoorAllowed && !IsUnderwaterScene()))return;
    if(automatic && IsUnderwaterScene()){RenderUnderwaterBubbles(cmd);return;}
    if(!m_grassOn)UpdateGrassTiles();
    const float* eye=m_frameEye;
    const float spacing=9.f;
    const int32_t cell[2]={int32_t(std::floor(eye[0]/spacing)),int32_t(std::floor(eye[2]/spacing))};
    const bool changed=m_ambientPlayfield!=m_skyPlayfield || style!=m_ambientStyleCached || cell[0]!=m_ambientCell[0] || cell[1]!=m_ambientCell[1];
    if(changed || m_frameClock-m_ambientRefresh>1.0) {
        m_ambientOriginCount=0;m_ambientRefresh=m_frameClock;m_ambientPlayfield=m_skyPlayfield;
        m_ambientStyleCached=style;m_ambientCell[0]=cell[0];m_ambientCell[1]=cell[1];
        for(int z=-5;z<=5;++z)for(int x=-5;x<=5;++x) {
            if(x*x+z*z>25)continue;
            const uint32_t seed=uint32_t(cell[0]+x)*73856093u^uint32_t(cell[1]+z)*19349663u;
            const float px=float(cell[0]+x)*spacing+spacing*(.15f+StrikeHash(seed,1)*.7f);
            const float pz=float(cell[1]+z)*spacing+spacing*(.15f+StrikeHash(seed,2)*.7f);
            float ground=0;uint32_t colour=0;
            bool found=GroundAt(px,pz,&ground,&colour,nullptr);
            // Native heights and tile colour also cover paving and ground outside the grass cache.
            if(!found && m_native.ground) {
                const auto& g=*m_native.ground;
                const int c=int(std::floor(px/g.cellX)),r=int(std::floor(pz/g.cellZ));
                if(c>=0 && r>=0 && c<int(g.cellsX) && r<int(g.cellsZ) && g.CellVisible(c,r)) {
                    const size_t at=size_t(r)*(g.cellsX+1)+c;
                    const float x=px/g.cellX-c,z=pz/g.cellZ-r;
                    ground=(1-z)*(g.heights[at]*(1-x)+g.heights[at+1]*x)+z*(g.heights[at+g.cellsX+1]*(1-x)+g.heights[at+g.cellsX+2]*x);
                    const uint16_t tile=g.codes[size_t(r)*g.cellsX+c]&0x3FFFu;
                    if(tile<g.tiles.size() && g.tiles[tile] && g.tiles[tile]->m_mean[0]>=0.f) {
                        const float* mean=g.tiles[tile]->m_mean;
                        colour=uint32_t(mean[0]*255.f)<<16|uint32_t(mean[1]*255.f)<<8|uint32_t(mean[2]*255.f);
                    }
                    found=true;
                }
            }
            if(found) {
                if(std::fabs(ground-eye[1])>15.f || CoveredAt(px,pz,ground))continue;
            } else {
                if(!floating)continue;
                ground=std::floor(eye[1]/4.f)*4.f-2.f+(StrikeHash(seed,3)-.5f)*6.f;
                if(CoveredAt(px,pz,ground))continue;
            }
            float kind=automatic ? ambient::Kind(m_skyPlayfield,colour,ambient::Hash(cell[0]+x,cell[1]+z,m_skyPlayfield)):
                style==1 ? 4.f:style==2 ? 0.f:style==3 ? 2.f:float(style+1);
            float* point=m_ambientOrigins[m_ambientOriginCount++];
            point[0]=px;point[1]=ground;point[2]=pz;point[3]=kind;
        }
    }
    if(!m_ambientOriginCount){if(m_dumpFile)std::fprintf(m_dumpFile,"# Ambient suppression: no matching uncovered terrain near the camera (zone %u, profile %d)\n",m_skyPlayfield,style);return;}
    RainFrame rf{};
    rf.viewProj=MulMatrix(m_view,m_proj);
    rf.prevViewProj=m_prevViewProjValid ? MulMatrix(m_prevView,m_prevProj):rf.viewProj;
    rf.view=m_view;std::memcpy(rf.camera,eye,3*sizeof(float));rf.camera[3]=TaaActive()?1.f:0.f;
    const double clock=ambient::Clock(m_frameClock,m_ambientClockEpoch);
    rf.time[0]=float(clock);rf.time[1]=float(clock-std::clamp(m_frameClock-m_ambientDrawClock,0.0,.1));
    m_ambientDrawClock=m_frameClock;
    rf.time[2]=std::clamp(NightAmount(),0.f,1.f);
    const bool shadowlands=m_skyPlayfield>=4000 && m_skyPlayfield<5000;
    const float frequency=ambient::Frequency(requested==0,shadowlands,areas::For(m_skyPlayfield)==areas::Biome::City,rf.time[2]);
    const float demand=ambient::Density(m_ambientMotes)*frequency;
    const uint32_t population=ambient::Population(demand);
    const uint32_t perAnchor=12u*population;
    rf.time[3]=float(m_ambientOriginCount*perAnchor);rf.fall[3]=float(perAnchor);
    rf.fall[0]=m_windDir[0]*m_windStrength;
    rf.fall[1]=0.f;rf.fall[2]=m_windDir[1]*m_windStrength;
    // Keep density steps linear above 1 too, instead of saturating the slider.
    rf.curtains[0]=demand/float(population);
    const auto look=requested==0 ? areas::AmbientLook(m_skyPlayfield):areas::MoteLook{{1.f,1.f,1.f},1.f,1.f};
    std::memcpy(rf.colour,look.colour,3*sizeof(float));
    rf.curtains[1]=look.speed;rf.curtains[2]=look.flutter;
    rf.colour[3]=ambient::Brightness(m_ambientBright)*(1.f-std::clamp(m_rain+m_storm,0.f,1.f)*.85f);
    if(m_terrainAmbient[3]>.5f)std::memcpy(rf.ambient,m_terrainAmbient,16);
    else ArgbTo4(m_rs[d3d::RS_AMBIENT],rf.ambient);
    SceneFog(rf.fogColour,rf.fogParams);OurSkyFog(rf.fogColour);
    rf.viewport[0]=float(m_scene->m_width);rf.viewport[1]=float(m_scene->m_height);
    rf.viewport[2]=1.f/rf.viewport[0];rf.viewport[3]=1.f/rf.viewport[1];
    rf.proj[0]=m_proj.m[2][2];rf.proj[1]=m_proj.m[3][2];rf.proj[2]=m_proj.m[0][0];rf.proj[3]=m_proj.m[1][1];
    RenderAmbientBatch(cmd,&rf,m_ambientOrigins,"ambient life");
    if(m_dumpFile) {
        unsigned kinds[10]{};for(unsigned i=0;i<m_ambientOriginCount;++i)++kinds[unsigned(m_ambientOrigins[i][3])];
        std::fprintf(m_dumpFile,"# Ambient kinds: dust %u, spores %u, fireflies %u, spirits %u, snow %u, embers %u, ash %u, pollen %u\n",kinds[0],kinds[2],kinds[4],kinds[5],kinds[6],kinds[7],kinds[8],kinds[9]);
        std::fprintf(m_dumpFile,"# Ambient life: %u terrain anchors, density %.2f, night %.2f, automatic %u, profile %d, frequency %.2f, particles %u\n",m_ambientOriginCount,m_ambientMotes,rf.time[2],unsigned(requested==0),style,rf.curtains[0],unsigned(rf.time[3]));
    }
}

void Device::RenderUnderwaterBubbles(VkCommandBuffer cmd)
{
    float ceiling=0;
    if(!IsUnderwaterScene()||!WaterSurfaceHeight(m_frameEye[0],m_frameEye[2],ceiling))return;
    float points[128][4]{};uint32_t count=0;float minCeiling=ceiling,maxCeiling=ceiling;
    const float spacing=4.f;
    const int cx=int(std::floor(m_frameEye[0]/spacing)),cz=int(std::floor(m_frameEye[2]/spacing));
    for(int z=-3;z<=3;++z)for(int x=-3;x<=3;++x){
        if(x*x+z*z>10)continue;
        const uint32_t seed=uint32_t(cx+x)*73856093u^uint32_t(cz+z)*19349663u;
        float px=float(cx+x)*spacing+spacing*(.2f+.6f*StrikeHash(seed,1));
        float pz=float(cz+z)*spacing+spacing*(.2f+.6f*StrikeHash(seed,2)),surface=0;
        if(!underwater::BubbleSurface(px,pz,surface,[this](float x,float z,float& h){return WaterSurfaceHeight(x,z,h);})||std::fabs(surface-ceiling)>.5f)continue;
        points[count][0]=px;points[count][1]=std::min(m_frameEye[1]-3.5f,surface-7.f);
        points[64+count][0]=surface;minCeiling=std::min(minCeiling,surface);maxCeiling=std::max(maxCeiling,surface);
        points[count][2]=pz;points[count][3]=13.f;++count;
    }
    if(!count)return;
    RainFrame rf{};rf.viewProj=MulMatrix(m_view,m_proj);
    rf.prevViewProj=m_prevViewProjValid?MulMatrix(m_prevView,m_prevProj):rf.viewProj;
    rf.view=m_view;std::memcpy(rf.camera,m_frameEye,3*sizeof(float));rf.camera[3]=TaaActive()?1.f:0.f;
    const double clock=ambient::Clock(m_frameClock,m_ambientClockEpoch);
    rf.time[0]=float(clock);rf.time[1]=float(clock-std::clamp(m_frameClock-m_ambientDrawClock,0.0,.1));
    m_ambientDrawClock=m_frameClock;
    const uint32_t perAnchor=4;
    rf.time[3]=float(count*perAnchor);rf.fall[3]=float(perAnchor);rf.fall[1]=ceiling;
    rf.curtains[0]=std::clamp(m_ambientMotes*.5f,0.f,1.f);
    rf.colour[3]=std::min(ambient::Brightness(m_ambientBright),1.5f);
    SceneFog(rf.fogColour,rf.fogParams);OurSkyFog(rf.fogColour);
    rf.viewport[0]=float(m_scene->m_width);rf.viewport[1]=float(m_scene->m_height);
    rf.viewport[2]=1.f/rf.viewport[0];rf.viewport[3]=1.f/rf.viewport[1];
    RenderAmbientBatch(cmd,&rf,points,"underwater bubbles");
    if(m_dumpFile)std::fprintf(m_dumpFile,"# Underwater bubbles: %u anchors, %u particles; surface %.3f, eye %.3f; local ceilings %.3f..%.3f; density %.4f; non-glowing, captured wet coverage with drift margin\n",count,count*perAnchor,ceiling,m_frameEye[1],minCeiling,maxCeiling,rf.curtains[0]);
}

void Device::RenderAmbientBatch(VkCommandBuffer cmd,const void* frame,const float (*points)[4],const char* profile,VkPipeline pipeline)
{
    const RainFrame& rf=*static_cast<const RainFrame*>(frame);
    EnsureRingSpace(sizeof(RainFrame)+sizeof(m_ambientOrigins)+sizeof(FrameLights)+1024);
    if(m_frameLightsDirty || m_frameLightsGeneration!=m_ringGeneration)WriteFrameLights();
    void* cpu=nullptr;const VkDeviceSize offset=Allocate(sizeof(rf),256,&cpu);std::memcpy(cpu,&rf,sizeof(rf));
    const VkDeviceSize origins=Allocate(sizeof(m_ambientOrigins),256,&cpu);std::memcpy(cpu,points,sizeof(m_ambientOrigins));
    Frame& f=m_frames[m_frameIndex];BeginRenderingOn(m_scene);
    const float sw=float(m_scene->m_width),sh=float(m_scene->m_height);
    VkViewport viewport{.5f,sh+.5f,sw,-sh,0.f,1.f};VkRect2D scissor{{0,0},{m_scene->m_width,m_scene->m_height}};
    vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline ? pipeline:m_ambientPipeline);
    VkDescriptorBufferInfo info[3]={{f.ring,offset,sizeof(rf)},{f.ring,m_frameLightsOffset,sizeof(FrameLights)},{f.ring,origins,sizeof(m_ambientOrigins)}};
    VkWriteDescriptorSet writes[3]={};const uint32_t bindings[3]={0,4,3};
    for(unsigned i=0;i<3;++i){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstBinding=bindings[i];
        writes[i].descriptorCount=1;writes[i].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;writes[i].pBufferInfo=&info[i];}
    vkCmdPushDescriptorSetKHR(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m_rainLayout,0,3,writes);
    vkCmdDraw(cmd,uint32_t(rf.time[3])*6u,1,0,0);EndRendering();ProfileMark(profile);
}

bool Device::LifeGroundAt(float x,float z,float& height) const
{
    if(GroundAt(x,z,&height,nullptr,nullptr))return true;
    if(!m_native.ground)return false;
    const auto& g=*m_native.ground;
    if(g.cellX<=0 || g.cellZ<=0)return false;
    const int c=int(std::floor(x/g.cellX)),r=int(std::floor(z/g.cellZ));
    if(c<0 || r<0 || c>=int(g.cellsX) || r>=int(g.cellsZ) || !g.CellVisible(c,r))return false;
    const size_t at=size_t(r)*(g.cellsX+1)+c;const float u=x/g.cellX-c,v=z/g.cellZ-r;
    height=(1-v)*(g.heights[at]*(1-u)+g.heights[at+1]*u)+v*(g.heights[at+g.cellsX+1]*(1-u)+g.heights[at+g.cellsX+2]*u);
    return std::isfinite(height);
}

void Device::RenderWorldLife(VkCommandBuffer cmd)
{
    if(m_worldLife<=.5f){m_worldLifeAnchors.clear();m_lifeShoreCount=0;m_lifeShoreRefresh=-1.;return;}
    if(!m_ambientPipeline || !m_scene || !m_hdr || !m_frameEyeValid || !m_skyPlayfield || m_indoors ||
       m_loginScene>.5f || IsUnderwaterScene())return;
    if(!m_grassOn && m_ambientMotes<=0.f && !m_native.ground)UpdateGrassTiles();
    m_worldLifeAnchors.erase(std::remove_if(m_worldLifeAnchors.begin(),m_worldLifeAnchors.end(),[&](const auto& a){return a.touched+8.<m_frameClock;}),m_worldLifeAnchors.end());
    const float night=std::clamp(NightAmount(),0.f,1.f);
    const auto region=areas::For(m_skyPlayfield);
    const bool insects=region!=areas::Biome::Snow && region!=areas::Biome::Volcanic && region!=areas::Biome::Ash;
    float points[128][4]{};unsigned count=0,kinds[4]{};
    struct Nearby {float distance;const WorldLifeAnchor* anchor;};std::vector<Nearby> nearby;
    for(const auto& a:m_worldLifeAnchors){float d=0;for(int k=0;k<3;++k)d+=(a.point[k]-m_frameEye[k])*(a.point[k]-m_frameEye[k]);if(d<36.f*36.f)nearby.push_back({d,&a});}
    std::sort(nearby.begin(),nearby.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
    for(const auto& n:nearby) {
        const auto& a=*n.anchor;const uint32_t kind=a.kind;
        if(kind>3 || kind==1 || kinds[kind]>=8 || count>=32)continue;
        if(kind==0 && (!insects || night<.35f || m_rain>.35f || m_pointLightScale<=0.f))continue;
        const float wet=life::DripAmount(m_wetness,m_rain);
        if(kind==3 && (wet<.015f || !m_weatherParams.enable))continue;
        float ground=0;
        if(kind==3 && (!LifeGroundAt(a.point[0],a.point[2],ground) || a.point[1]<ground+.35f))continue;
        std::memcpy(points[count],a.point,12);points[count][3]=kind==0?14.f:kind==2?15.f:16.f;
        if(kind==0)points[count][1]-=.18f;
        points[64+count][0]=ground+.05f;points[64+count][1]=kind==3?wet:1.f;
        if(m_dumpFile)std::fprintf(m_dumpFile,"# World emitter: kind %u at %.4f %.4f %.4f; strength %.3f; ground %.3f\n",unsigned(points[count][3]),points[count][0],points[count][1],points[count][2],points[64+count][1],ground);
        ++count;++kinds[kind];
    }
    // Habitat queries run at most once per second, use captured water coverage
    // and require a shallow bank nearby. No animals floating over dry ground.
    float moved=0;for(int k=0;k<3;++k)moved+=(m_frameEye[k]-m_lifeShoreEye[k])*(m_frameEye[k]-m_lifeShoreEye[k]);
    if(m_lifeShoreRefresh<0 || moved>36.f || m_frameClock-m_lifeShoreRefresh>1.5) {
        m_lifeShoreRefresh=m_frameClock;m_lifeShoreCount=0;std::memcpy(m_lifeShoreEye,m_frameEye,12);
        const auto biome=areas::For(m_skyPlayfield);
        const bool habitat=biome!=areas::Biome::Volcanic && biome!=areas::Biome::Snow && biome!=areas::Biome::Ash;
        const int cx=int(std::floor(m_frameEye[0]/4.f)),cz=int(std::floor(m_frameEye[2]/4.f));
        if(habitat)for(int z=-4;z<=4 && m_lifeShoreCount<8;++z)for(int x=-4;x<=4 && m_lifeShoreCount<8;++x) {
            if(x*x+z*z>16)continue;
            const float px=float(cx+x)*4.f+1.3f,pz=float(cz+z)*4.f+1.7f;
            float surface=0,ground=0;
            if(!WaterSurfaceHeight(px,pz,surface) || !LifeGroundAt(px,pz,ground) || ground>surface || surface-ground>1.8f || std::fabs(surface-m_frameEye[1])>8.f)continue;
            bool bank=false;
            for(int side=0;side<4;++side){float h=0;const float dx=side<2?(side==0?-2.f:2.f):0.f,dz=side>=2?(side==2?-2.f:2.f):0.f;if(LifeGroundAt(px+dx,pz+dz,h) && h>=surface-.12f)bank=true;}
            if(!bank || CoveredAt(px,pz,surface))continue;
            bool room=true;
            for(int side=0;side<4;++side){
                float h=0,w=0;const float dx=side<2?(side==0?-.75f:.75f):0.f,dz=side>=2?(side==2?-.75f:.75f):0.f;
                if(!WaterSurfaceHeight(px+dx,pz+dz,w) || std::fabs(w-surface)>.15f || !LifeGroundAt(px+dx,pz+dz,h) || h>=surface-.02f)room=false;
            }
            if(!room)continue;
            float* p=m_lifeShoreOrigins[m_lifeShoreCount++];p[0]=px;p[1]=surface;p[2]=pz;p[3]=17.f;
        }
    }
    unsigned shore=0;
    if(m_rain<.45f)for(unsigned i=0;i<m_lifeShoreCount && count<40;++i) {
        // Revalidate wet coverage while reusing the slower bank search.
        float surface=0;const float* p=m_lifeShoreOrigins[i];
        if(!WaterSurfaceHeight(p[0],p[2],surface) || std::fabs(surface-p[1])>.15f)continue;
        std::memcpy(points[count],p,16);points[64+count][1]=1.f;++count;++shore;
    }
    if(!count)return;
    RainFrame rf{};rf.view=m_aoProjValid?m_aoView:m_view;
    rf.viewProj=MulMatrix(rf.view,m_aoProjValid?m_aoProj:m_proj);rf.prevViewProj=m_prevViewProjValid?MulMatrix(m_prevView,m_prevProj):rf.viewProj;
    std::memcpy(rf.camera,m_frameEye,12);rf.camera[3]=TaaActive()?1.f:0.f;
    rf.time[0]=float(std::fmod(m_frameClock,4096.));rf.time[1]=float(std::fmod(m_frameClock-std::clamp(double(m_frameDt),0.,.1),4096.));rf.time[2]=night;
    rf.time[3]=float(count*3);rf.fall[3]=3.f;rf.colour[3]=1.f;
    rf.viewport[0]=float(m_scene->m_width);rf.viewport[1]=float(m_scene->m_height);rf.viewport[2]=1.f/rf.viewport[0];rf.viewport[3]=1.f/rf.viewport[1];
    SceneFog(rf.fogColour,rf.fogParams);OurSkyFog(rf.fogColour);RenderAmbientBatch(cmd,&rf,points,"world activity");
    if(m_dumpFile)std::fprintf(m_dumpFile,"# World activity: moth lamps %u, damaged equipment %u, wet outlets %u, shoreline habitats %u; sprites %u; bounded 120\n",kinds[0],kinds[2],kinds[3],shore,count*3);
}

void Device::CaptureShipBeacons(uint32_t primitive,const FvfLayout& layout,const void* vertices,uint32_t vertexCount,
                                const uint16_t* indices,uint32_t indexCount,uint64_t key)
{
    if(!ship::ImmersiveEnabled(m_immersiveShips,m_skyPlayfield,m_indoors) || m_shipLights<=.5f || !vertices || layout.offset[0]<0)return;
    if(primitive<d3d::TriangleList || primitive>d3d::TriangleFan)return;
    ShipBeaconSet* set=nullptr;
    for(auto& s:m_shipBeacons)if(s.key==key && s.seen!=~0ull){set=&s;break;}
    bool fresh=!set;
    if(!set)for(auto& s:m_shipBeacons)if(s.seen==~0ull || s.seen+1<m_frameNumber){set=&s;break;}
    if(!set)return;
    if(set->seen==m_frameNumber && set->key==key)return;
    if(fresh) {
        using namespace attachment;
        auto at=[&](uint32_t i) {
            Point p{};std::memcpy(p.data(),static_cast<const uint8_t*>(vertices)+size_t(i)*layout.stride+layout.offset[0],12);
            Point out{};for(int k=0;k<3;++k)out[k]=p[0]*m_world.m[0][k]+p[1]*m_world.m[1][k]+p[2]*m_world.m[2][k]+m_world.m[3][k];return out;
        };
        const uint32_t count=indices ? indexCount:vertexCount;
        auto index=[&](uint32_t i){return indices ? uint32_t(indices[i]):i;};
        Point lo={1e30f,1e30f,1e30f},hi={-1e30f,-1e30f,-1e30f};
        for(uint32_t i=0;i<count;++i)if(index(i)<vertexCount) {
            Point p=at(index(i));for(int k=0;k<3;++k){if(!std::isfinite(p[k]))return;lo[k]=std::min(lo[k],p[k]);hi[k]=std::max(hi[k],p[k]);}
        }
        const float width=std::max(hi[0]-lo[0],hi[2]-lo[2]);
        if(width<2.f || width>4096.f)return;
        d3d::Matrix inverse;if(!InvertMatrix(m_world,&inverse))return;
        const float x=hi[0]-lo[0],z=hi[2]-lo[2];
        const int side=std::min(x,z)<.5f ? (x>=z ? 0:2):(x<z ? 0:2);
        Point targets[3],closest[3];float best[3]={1e30f,1e30f,1e30f};
        for(int i=0;i<3;++i) {
            targets[i]={(lo[0]+hi[0])*.5f,hi[1],(lo[2]+hi[2])*.5f};
            if(i<2){targets[i][side]=i==0 ? lo[side]:hi[side];targets[i][1]=lo[1]+.65f*(hi[1]-lo[1]);}
        }
        auto triangle=[&](uint32_t ia,uint32_t ib,uint32_t ic) {
            ia=index(ia);ib=index(ib);ic=index(ic);if(ia>=vertexCount || ib>=vertexCount || ic>=vertexCount)return;
            const Point a=at(ia),b=at(ib),c=at(ic);
            for(int i=0;i<3;++i){Point q=Closest(targets[i],a,b,c);float d=Dot(Sub(q,targets[i]),Sub(q,targets[i]));if(d<best[i]){best[i]=d;closest[i]=q;}}
        };
        if(primitive==d3d::TriangleList)for(uint32_t i=0;i+2<count;i+=3)triangle(i,i+1,i+2);
        else if(primitive==d3d::TriangleStrip)for(uint32_t i=0;i+2<count;++i)triangle(i,i+1,i+2);
        else for(uint32_t i=1;i+1<count;++i)triangle(0,i,i+1);
        for(int i=0;i<3;++i) {
            if(best[i]>=1e30f)return;
            // Attach to an actual drawn triangle, not an empty AABB corner or
            // unused shared-buffer vertices. A tiny outward bias avoids z fighting.
            Point q=closest[i];Point delta=Sub(targets[i],q);float len=std::sqrt(Dot(delta,delta));
            if(len>.001f)q=Add(q,delta,.006f/len);else q[1]+=.006f;
            for(int k=0;k<3;++k)set->local[i][k]=q[0]*inverse.m[0][k]+q[1]*inverse.m[1][k]+q[2]*inverse.m[2][k]+inverse.m[3][k];
        }
    }
    bool continuous=!fresh && set->seen!=~0ull && set->seen+1>=m_frameNumber;
    if(continuous) {
        std::memcpy(set->previous,set->points,sizeof(set->points));
        set->previousView=set->view;set->previousProj=set->proj;
    }
    set->view=m_view;set->proj=m_proj;
    set->skyCamera=VisualKind(m_drawVisualKind)==VisualKind::Sky || (m_drawMesh && m_drawMesh->skyScenery) ||
        (m_gameMainValid && m_view.m[3][0]==0.f && m_view.m[3][1]==0.f && m_view.m[3][2]==0.f);
    set->key=key;set->seen=m_frameNumber;
    for(int i=0;i<3;++i) {
        const float* p=set->local[i];
        for(int k=0;k<3;++k)set->points[i][k]=p[0]*m_world.m[0][k]+p[1]*m_world.m[1][k]+p[2]*m_world.m[2][k]+m_world.m[3][k];
        set->points[i][3]=float(10+i);
    }
    if(!continuous) {
        std::memcpy(set->previous,set->points,sizeof(set->points));
        set->previousView=set->view;set->previousProj=set->proj;
    }
}

void Device::FillShipLights(FrameLights* fl)
{
    std::memset(fl->shipLightPos,0,sizeof(fl->shipLightPos));
    std::memset(fl->shipLightColour,0,sizeof(fl->shipLightColour));
    std::memset(fl->shipLightConfig,0,sizeof(fl->shipLightConfig));
    if(!ship::ImmersiveEnabled(m_immersiveShips,m_skyPlayfield,m_indoors) || m_shipLights<=.5f || m_shipLightPower<=0.f)return;
    struct Candidate{float distance;const float* point;};Candidate candidates[48];unsigned count=0;
    for(const auto& set:m_shipBeacons)if(!set.skyCamera && set.seen!=~0ull && set.seen+1>=m_frameNumber)
        for(const auto& p:set.points){float d=0;for(int k=0;k<3;++k)d+=(p[k]-m_frameEye[k])*(p[k]-m_frameEye[k]);
            if(d<40000.f)candidates[count++]={d,p};}
    std::sort(candidates,candidates+count,[](const auto& a,const auto& b){return a.distance<b.distance;});
    count=std::min(count,8u);fl->shipLightConfig[0]=float(count);
    for(unsigned i=0;i<count;++i) {
        const float* p=candidates[i].point;std::memcpy(fl->shipLightPos[i],p,12);fl->shipLightPos[i][3]=8.f;
        const unsigned colour=unsigned(p[3]+.5f)-10;
        const float rgb[3][3]={{2.4f,.035f,.012f},{.025f,1.8f,.08f},{2.f,2.f,1.8f}};
        const float phase=float(std::fmod(m_frameClock,1.6));
        const float pulse=colour==2 ? (phase<.09f || (phase>.19f && phase<.28f) ? 1.f:.06f):1.f;
        for(unsigned c=0;c<3;++c)fl->shipLightColour[i][c]=rgb[std::min(colour,2u)][c]*pulse*std::clamp(m_shipLightPower,0.f,1.f);
    }
}

void Device::RenderShipBeacons(VkCommandBuffer cmd)
{
    if(!ship::ImmersiveEnabled(m_immersiveShips,m_skyPlayfield,m_indoors) || m_shipLights<=.5f || !m_ambientPipeline || !m_scene || !m_hdr || !m_frameEyeValid)return;
    unsigned total=0;
    for(const auto& set:m_shipBeacons)if(set.seen==m_frameNumber) {
        float points[128][4]={};
        for(unsigned i=0;i<3;++i){std::memcpy(points[i],set.points[i],16);std::memcpy(points[64+i],set.previous[i],16);}
        RainFrame rf{};
        // Sky scenery may be drawn with a translation-free view or a different
        // far projection. Replay its own camera, not the last world/UI view.
        rf.viewProj=MulMatrix(set.view,set.proj);rf.prevViewProj=MulMatrix(set.previousView,set.previousProj);rf.view=set.view;
        d3d::Matrix inverse;if(!InvertMatrix(set.view,&inverse))continue;
        for(unsigned k=0;k<3;++k)rf.camera[k]=inverse.m[3][k];rf.camera[3]=TaaActive()?1.f:0.f;
        rf.time[0]=rf.time[1]=float(m_frameClock);rf.time[3]=3.f;rf.fall[3]=1.f;
        rf.curtains[0]=1.f;rf.colour[3]=1.f;
        rf.viewport[0]=float(m_scene->m_width);rf.viewport[1]=float(m_scene->m_height);
        rf.viewport[2]=1.f/rf.viewport[0];rf.viewport[3]=1.f/rf.viewport[1];
        RenderAmbientBatch(cmd,&rf,points,"ship navigation lights");total+=3;
    }
    if(total && m_dumpFile)std::fprintf(m_dumpFile,"# Ship navigation: %u depth-tested beacons; original per-ship cameras; at most 8 nearby world-space unshadowed lights\n",total);

}

// The rain, over the finished scene (EndScene: its rendering just closed).
void Device::RenderRain(VkCommandBuffer cmd)
{
    const WeatherParams& P = m_weatherParams;
    // How hard it rains: forced, or the game's weather while it hands it over (over without a hand-off for half a
    // second), eased in and out over a few seconds as rain comes and goes.
    const double now = m_frameClock;
    const bool first = m_rainLastClock < 0.0;    // (a forced storm there from the start: no easing in - the demo)
    const float dt = first ? 0.0f : float(std::clamp(now - m_rainLastClock, 0.0, 0.25));
    m_rainLastClock = now;
    float target = 0.0f, skyTarget = 0.0f;
    if (P.enable && !m_indoors) {
        const auto selected = SelectWeather(m_weatherMode, m_weatherAmount);
        if (selected.forced) {
            target = selected.rain;
            skyTarget = selected.storm;
        }
        else if (P.force > 0.0f || P.stormForce > 0.0f)
            target = skyTarget = std::min(std::max(P.force, P.stormForce), 1.0f);   // (forced: rain, or a thunderstorm's)
        else if (now - m_weatherGameTime < 0.5) {
            // The game's weather (0..1: its rain is intensity^3 x kGameRainMax) - from where its own rain shows: below
            // ~0.25 it draws next to nothing (a lingering 0.13 left a constant drizzle here, its drops long streaks
            // across the sky).
            const float weather = std::cbrt(std::max(m_weatherGame.precipitation, 0.0f) / kGameRainMax);
            target = std::clamp((weather - kGameRainFrom) / (1.0f - kGameRainFrom), 0.0f, 1.0f);
            // Its sky: a storm's as soon as it really rains - the game's heaviest rain seen is ~0.3 here (its
            // precipitation 0.012 .. 0.016: our rain only ~0.1), which a storm's sky must answer in full (the user:
            // rain under hardly any of our clouds).
            skyTarget = SkyStep(0.10f, 0.28f, weather);
        }
        // The game's lightning: a storm's sky too, rain or none (the user: strikes all round under an open sky) - most
        // of it for one strike, all of it for a few; held two minutes past the last, then gone over another.
        if (m_weatherMode < 0.5f && now - m_lastGameStrike < 180.0) {
            const float since = float(now - m_lastGameStrike);
            const float hold = 1.0f - SkyStep(120.0f, 180.0f, since);
            skyTarget = std::max(skyTarget, (0.75f + 0.25f * SkyStep(1.0f, 2.0f, m_strikeHeat)) * hold);
        }
    }
    m_strikeHeat *= std::exp(-dt / 45.0f);
    m_rain += (target - m_rain) * (1.0f - std::exp(-dt / 2.5f));
    if (target == 0.0f && m_rain < 0.003f)
        m_rain = 0.0f;
    // (The sky rolls in over some seconds - not dark at a strike's flash - and clears slower than the rain stops.)
    const float skySeconds = m_weatherMode > 0.5f ? 3.0f : skyTarget > m_stormSky ? 12.0f : 60.0f;
    m_stormSky += (skyTarget - m_stormSky) * (1.0f - std::exp(-dt / skySeconds));
    if (first && (m_weatherMode > 0.5f || P.force > 0.0f || P.stormForce > 0.0f)) {
        m_rain = target;
        m_stormSky = skyTarget;
    }
    if (skyTarget == 0.0f && m_stormSky < 0.003f)
        m_stormSky = 0.0f;
    const bool fromGame = now - m_weatherGameTime < 0.5;
    if (fromGame && ++m_rainLogFrame % 600 == 1)
        Log("weather: the game's precipitation %.4f, wind %.2f %.2f %.2f, colour %06x, fall %.2f, wind scale %.3f, "
            "opacity %.2f -> rain %.2f (target %.2f), storm sky %.2f (target %.2f)", double(m_weatherGame.precipitation),
            double(m_weatherGame.wind[0]), double(m_weatherGame.wind[1]), double(m_weatherGame.wind[2]), m_weatherGame.colour,
            double(m_weatherGame.fallSpeed), double(m_weatherGame.windScale), double(m_weatherGame.opacity),
            double(m_rain), double(target), double(m_stormSky), double(skyTarget));
    m_rainClock += dt;
    // The ground soaked by the rain (RVK_RainWet): wet in half a minute of rain, dry over minutes after; puddles slower
    // to gather, slower to go. Where it lies: the rain's cover map (the sand map's, built while it rains or the ground
    // is wet - roofs and canopies keep the ground under them dry, and the rain off it).
    {
        const float wetTarget = P.enable ? std::clamp(m_rain, 0.0f, 1.0f) * std::max(m_rainWet, 0.0f) : 0.0f;
        life::AccumulateRain(dt,wetTarget,m_wetness,m_puddles);
        if (P.enable && (m_rain > 0.01f || m_wetness > 0.01f)) {
            if (!SandActive())
                UpdateSandMap();                 // (a sandstorm's volume keeps it already)
            if (!RainCoverMap(m_rainCoverOut))
                std::memset(m_rainCoverOut, 0, sizeof(m_rainCoverOut));
        } else {
            std::memset(m_rainCoverOut, 0, sizeof(m_rainCoverOut));
        }
    }
    if (m_rain <= 0.0f || !m_rainPipeline || !m_scene || !m_hdr)
        return;
    const uint32_t drops = std::min(uint32_t(float(kRainMaxDrops) * m_rain * std::clamp(P.amount, 0.0f, 4.0f)), 4u * kRainMaxDrops);
    if (!drops)
        return;

    // The wind leans the rain (the game's, smoothed; at most RVK_RainLean of the fall - ~17 degrees: the game's storms
    // blow ~40 units a second, and capped at 45 degrees the rain came in near level - the user) - without one, the
    // shared wind's (wind.cpp), as hard as the storm.
    const float stormLean = 4.0f * m_storm * std::max(m_windStormScale, 0.0f);
    const float shared[3] = {m_windDir[0] * stormLean, 0.0f, m_windDir[1] * stormLean};
    for (int i = 0; i < 3; ++i) {
        const float w = fromGame ? m_weatherGame.wind[i] : shared[i];
        m_rainWind[i] += (w - m_rainWind[i]) * (1.0f - std::exp(-dt / 1.5f));
    }
    float wind[3] = {m_rainWind[0], 0.0f, m_rainWind[2]};
    const float wl = std::hypot(wind[0], wind[2]);
    const float fallSpeed = std::clamp(P.speed, 1.0f, 60.0f);   // RVK_RainSpeed
    const float maxLean = std::clamp(P.lean, 0.0f, 1.0f) * fallSpeed;
    if (wl > maxLean) { const float k = wl > 1e-4f ? maxLean / wl : 0.0f; wind[0] *= k; wind[2] *= k; }
    // The drops' way so far, added up (rain.vert: a drop's place from it, so a change of lean moves them on, never
    // jumps them); wrapped now and then (one jump a few hours apart).
    const float velocity[3] = {wind[0], -fallSpeed, wind[2]};
    for (int i = 0; i < 3; ++i) {
        m_rainDrift[i] += double(velocity[i]) * dt;
        if (std::fabs(m_rainDrift[i]) > 30000.0) m_rainDrift[i] = std::fmod(m_rainDrift[i], 30000.0);
    }

    const auto& vm = m_view.m;
    float eye[3];
    for (int i = 0; i < 3; ++i)
        eye[i] = -(vm[3][0] * vm[i][0] + vm[3][1] * vm[i][1] + vm[3][2] * vm[i][2]);
    RainFrame rf{};
    rf.viewProj = MulMatrix(m_view, m_proj);
    rf.prevViewProj = m_prevViewProjValid ? MulMatrix(m_prevView, m_prevProj) : rf.viewProj;
    rf.view = m_view;
    rf.camera[0] = eye[0];
    rf.camera[1] = eye[1];
    rf.camera[2] = eye[2];
    rf.camera[3] = TaaActive() ? 1.0f : 0.0f;
    rf.time[0] = float(std::fmod(m_rainClock, 3600.0));
    rf.time[1] = float(std::fmod(m_rainClock - dt, 3600.0));
    rf.time[2] = m_rain;
    rf.time[3] = float(drops);
    rf.fall[0] = wind[0];
    rf.fall[1] = -fallSpeed;
    rf.fall[2] = wind[2];
    rf.fall[3] = kRainBox;
    for (int i = 0; i < 3; ++i) rf.drift[i] = float(m_rainDrift[i]);
    // In a storm the gust fronts (wind.glsl Gust) lean the rain harder as they pass, and gather it into curtains.
    const float stormy = std::clamp(m_storm * std::max(m_windStormScale, 0.0f), 0.0f, 1.5f);
    rf.drift[3] = 0.4f * maxLean * stormy;   // (a gust front's extra lean: a little - the rain stays steep)
    rf.curtains[0] = std::min(stormy, 1.0f);
    rf.curtains[1] = std::clamp(P.length, 0.02f, 5.0f) / fallSpeed;   // (RVK_RainLength: the streak, as seconds of its fall)
    // The game's drop colour tints it (a colourless one: plain water); its opacity is the rain's own.
    const uint32_t c = fromGame && m_weatherGame.colour ? m_weatherGame.colour : 0xC8D0D8u;
    rf.colour[0] = float((c >> 16) & 0xFF) / 255.0f;
    rf.colour[1] = float((c >> 8) & 0xFF) / 255.0f;
    rf.colour[2] = float(c & 0xFF) / 255.0f;
    {   // (Water: the game's colour only a light tint, at about its brightness or more - its storms hand over a pure
        // green, 006600, that made the drops solid green lines.)
        const float l = 0.3f * rf.colour[0] + 0.59f * rf.colour[1] + 0.11f * rf.colour[2];
        const float scale = l > 1e-3f ? std::max(0.85f / l, 1.0f) : 1.0f;
        for (int i = 0; i < 3; ++i) rf.colour[i] = std::min((l + (rf.colour[i] - l) * 0.2f) * scale, 1.2f);
    }
    const float bright = std::clamp(P.brightness, 0.0f, 4.0f);
    for (int i = 0; i < 3; ++i)
        rf.colour[i] *= bright;
    rf.colour[3] = 0.22f;                       // (fairly see-through - the user: not solid)
    if (m_terrainAmbient[3] > 0.5f)
        std::memcpy(rf.ambient, m_terrainAmbient, 16);
    else
        ArgbTo4(m_rs[d3d::RS_AMBIENT], rf.ambient);
    SceneFog(rf.fogColour, rf.fogParams);   // (the scene's: the render states hold the interface's by now)
    OurSkyFog(rf.fogColour);
    rf.viewport[0] = float(m_scene->m_width);
    rf.viewport[1] = float(m_scene->m_height);
    rf.viewport[2] = 1.0f / rf.viewport[0];
    rf.viewport[3] = 1.0f / rf.viewport[1];
    rf.proj[0] = m_proj.m[2][2];
    rf.proj[1] = m_proj.m[3][2];
    rf.proj[2] = m_proj.m[0][0];
    rf.proj[3] = m_proj.m[1][1];

    EnsureRingSpace(2 * sizeof(RainFrame) + sizeof(FrameLights) + 1024);
    if (m_frameLightsDirty || m_frameLightsGeneration != m_ringGeneration)
        WriteFrameLights();
    void* cpu = nullptr;
    const VkDeviceSize offset = Allocate(sizeof(RainFrame), 256, &cpu);
    std::memcpy(cpu, &rf, sizeof(rf));
    const uint32_t splashes = m_splashPipeline && m_depthView
                                  ? uint32_t(float(kSplashMax) * m_rain * std::clamp(P.splashes, 0.0f, 3.0f)) : 0u;
    VkDeviceSize splashOffset = 0;
    if (splashes) {
        RainFrame sf = rf;
        sf.time[3] = float(splashes);
        void* scpu = nullptr;
        splashOffset = Allocate(sizeof(RainFrame), 256, &scpu);
        std::memcpy(scpu, &sf, sizeof(sf));
    }
    Frame& f = m_frames[m_frameIndex];

    // The rain layer (HDR): the drops' look drawn there alone - the tone mapping lays them over the picture as water
    // (the scene's pass then takes only their motion, for the temporal filter).
    if (m_rainNearPipeline && m_hdr &&
        (!m_rainNear || m_rainNear->m_width != m_scene->m_width || m_rainNear->m_height != m_scene->m_height)) {
        if (m_rainNear) DestroyTexture(m_rainNear);
        m_rainNear = CreateImage(m_scene->m_width, m_scene->m_height, Format::RGBA16F, 1, true);
    }
    const bool nearLayer = m_rainNearPipeline && m_hdr && m_rainNear;
    VkDeviceSize motionOffset = offset;
    if (nearLayer) {
        RainFrame mf = rf;
        mf.curtains[2] = 1.0f;
        void* mcpu = nullptr;
        motionOffset = Allocate(sizeof(RainFrame), 256, &mcpu);
        std::memcpy(mcpu, &mf, sizeof(mf));
    }

    BeginRenderingOn(m_scene);
    const float sw = float(m_scene->m_width), sh = float(m_scene->m_height);
    VkViewport viewport{0.5f, sh + 0.5f, sw, -sh, 0.0f, 1.0f};   // the scene draws into a flipped viewport
    VkRect2D scissor{{0, 0}, {m_scene->m_width, m_scene->m_height}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_rainPipeline);
    VkDescriptorBufferInfo blockInfo{f.ring, motionOffset, sizeof(RainFrame)};
    VkDescriptorBufferInfo lightsInfo{f.ring, m_frameLightsOffset, sizeof(FrameLights)};
    // (The cover map: unread without one - FL.cover.z 0.)
    const bool coverMap = m_rainCover && m_rainCover->m_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo coverInfo{m_pointSampler, coverMap ? m_rainCover->m_view : m_blackTexture->m_view,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[3] = {};
    for (int i = 0; i < 3; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    }
    writes[0].dstBinding = 0;
    writes[0].pBufferInfo = &blockInfo;
    writes[1].dstBinding = 4;
    writes[1].pBufferInfo = &lightsInfo;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].pImageInfo = &coverInfo;
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_rainLayout, 0, 3, writes);
    vkCmdDraw(cmd, drops * 6, 1, 0, 0);
    EndRendering();

    // The streaks again into the rain layer alone (cleared; the scene's depth tested): the tone mapping takes them
    // apart from what is behind them, so the storm's fog and the haze veil what is behind by its own distance and
    // the drops - a few units off - not at all. (Else a drop over the far land or the sky was fogged as far away as
    // they are: streaks vanishing where they crossed the horizon - the user.)
    if (nearLayer) {
        blockInfo.offset = offset;               // (the drops' look)
        {
            Transition(cmd, m_rainNear, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            ImageBarrier(cmd, m_depth, VK_IMAGE_ASPECT_DEPTH_BIT, m_depthLayout, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                         VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                         VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                         VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
            m_depthLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            color.imageView = m_rainNear->m_view;
            color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            depth.imageView = m_depthView;
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo nri{VK_STRUCTURE_TYPE_RENDERING_INFO};
            nri.renderArea = {{0, 0}, {m_scene->m_width, m_scene->m_height}};
            nri.layerCount = 1;
            nri.colorAttachmentCount = 1;
            nri.pColorAttachments = &color;
            nri.pDepthAttachment = &depth;
            vkCmdBeginRendering(cmd, &nri);
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            vkCmdSetScissor(cmd, 0, 1, &scissor);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_rainNearPipeline);
            vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_rainLayout, 0, 3, writes);
            vkCmdDraw(cmd, drops * 6, 1, 0, 0);
            // Our lightning bolt (RVK_StormBolt): its strokes as the flash's, the fog between it and the eye taken off.
            const double since = m_frameClock - m_flashStart;
            const uint32_t segs = uint32_t(m_boltSegs.size() / 8);
            if (m_boltPipeline && m_stormBolt > 0.0f && segs && since >= 0.0 && since < 0.6) {
                const float bright = FlashEnvelope(since, m_flashSeed) * (1.0f - std::clamp(float(since - 0.35) / 0.25f, 0.0f, 1.0f));
                float mid[3] = {0.5f * (m_boltSegs[0] + m_boltSegs[(segs - 1) * 8 + 4]), 0.5f * (m_boltSegs[1] + m_boltSegs[(segs - 1) * 8 + 5]),
                                0.5f * (m_boltSegs[2] + m_boltSegs[(segs - 1) * 8 + 6])};
                const float through = SandFogOn() ? SandFogThrough(m_frameEye, mid) : 1.0f;
                if (bright > 0.01f) {
                    const size_t blockSize = sizeof(float) * (4 + 8 * kBoltMaxSegments);
                    void* bcpu = nullptr;
                    const VkDeviceSize boltOffset = Allocate(blockSize, 256, &bcpu);
                    float* bf = static_cast<float*>(bcpu);
                    std::memset(bf, 0, blockSize);
                    bf[0] = float(std::min(segs, kBoltMaxSegments));
                    bf[1] = 6.0f * bright * std::clamp(m_stormBolt, 0.0f, 3.0f) * std::max(through, 0.15f);
                    std::memcpy(bf + 4, m_boltSegs.data(), sizeof(float) * 8 * std::min(segs, kBoltMaxSegments));
                    VkDescriptorBufferInfo boltInfo{f.ring, boltOffset, blockSize};
                    VkWriteDescriptorSet bw = writes[0];
                    bw.dstBinding = 3;
                    bw.pBufferInfo = &boltInfo;
                    VkWriteDescriptorSet boltWrites[4] = {writes[0], writes[1], writes[2], bw};
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_boltPipeline);
                    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_rainLayout, 0, 4, boltWrites);
                    vkCmdDraw(cmd, std::min(segs, kBoltMaxSegments) * 6, 1, 0, 0);
                }
            }
            vkCmdEndRendering(cmd);
            m_rainNearFrame = m_frameNumber;
        }
    }
    ProfileMark("rain");

    // The splashes: the scene's depth readable (vertex and fragment shaders), the targets without it.
    if (!splashes)
        return;
    ImageBarrier(cmd, m_depth, VK_IMAGE_ASPECT_DEPTH_BIT, m_depthLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    m_depthLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    Texture* targets[5] = {m_scene, m_glow, m_localFraction, m_motionVectors, m_albedo};
    VkRenderingAttachmentInfo colors[5] = {};
    for (int i = 0; i < 5; ++i) {
        Transition(cmd, targets[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        colors[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colors[i].imageView = targets[i]->m_view;
        colors[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colors[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        colors[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {m_scene->m_width, m_scene->m_height}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 5;
    ri.pColorAttachments = colors;
    vkCmdBeginRendering(cmd, &ri);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_splashPipeline);
    VkDescriptorBufferInfo splashInfo{f.ring, splashOffset, sizeof(RainFrame)};
    VkDescriptorImageInfo depthInfo{m_pointSampler, m_depthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet splashWrites[4] = {writes[0], writes[1], {}, writes[2]};
    splashWrites[0].pBufferInfo = &splashInfo;
    splashWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    splashWrites[2].dstBinding = 1;
    splashWrites[2].descriptorCount = 1;
    splashWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    splashWrites[2].pImageInfo = &depthInfo;
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_rainLayout, 0, 4, splashWrites);
    vkCmdDraw(cmd, splashes * 6, 1, 0, 0);
    vkCmdEndRendering(cmd);
    ProfileMark("rain splashes");
}

// Lightning (docs/storm-plan.md phase 3). The game's own strikes - its bolts (VisualLightning_t, drawn as they are),
// its thunder, and a glow over the clouds (VisualCloudlight_t: an additive mesh near the strike whose colours pulse
// with it, left out with the new weather - Draw) - tell when and where; each strike lights the land by its surfaces'
// colour and the clouds round it (tonemap.frag) with a flash of our own: a stroke, one or two return strokes a tenth of
// a second apart, a short afterglow - not the glow's frame-to-frame flicker.

void Device::TriggerLightning(const float pos[3])
{
    m_flashStart = m_frameClock;
    std::memcpy(m_flashPos, pos, sizeof(m_flashPos));
    m_flashSeed = ++m_flashCount * 2654435761u;
    // Its bolt: from the cloud base over the strike down to the ground under it (the terrain known there, else the
    // ground under the eye).
    float ground = m_frameEye[1] - 2.0f, y;
    if (GroundAt(pos[0], pos[2], &y, nullptr, nullptr)) ground = y;
    else if (CoarseTerrainAt(pos[0], pos[2]) > -1e8f) ground = CoarseTerrainAt(pos[0], pos[2]);
    const float base = std::max(m_cloudBase > 1.0f ? m_cloudBase : m_frameEye[1] + 400.0f, ground + 120.0f);
    const float top[3] = {pos[0] + (StrikeHash(m_flashSeed, 21) - 0.5f) * 60.0f, base, pos[2] + (StrikeHash(m_flashSeed, 22) - 0.5f) * 60.0f};
    const float bottom[3] = {pos[0], ground, pos[2]};
    MakeBolt(top, bottom, m_flashSeed);
}

// A bolt's segments (m_boltSegs): the channel split again and again with its middle pushed aside (less each time: a
// jagged line at every scale), a few branches off it going down and out, dimmer and thinner.
void Device::MakeBolt(const float top[3], const float bottom[3], uint32_t seed)
{
    m_boltSegs.clear();
    struct P { float x, y, z; };
    uint32_t salt = 100;
    auto rnd = [&]() { return StrikeHash(seed, salt++) - 0.5f; };
    auto channel = [&](P a, P b, int levels, float jag, float width, float bright) {
        std::vector<P> pts{a, b};
        float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
        float amount = len * jag;
        for (int l = 0; l < levels; ++l) {
            std::vector<P> next;
            next.reserve(pts.size() * 2);
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                const P& p = pts[i];
                const P& q = pts[i + 1];
                next.push_back(p);
                next.push_back({0.5f * (p.x + q.x) + rnd() * amount, 0.5f * (p.y + q.y) + rnd() * amount * 0.4f,
                                0.5f * (p.z + q.z) + rnd() * amount});
            }
            next.push_back(pts.back());
            pts.swap(next);
            amount *= 0.55f;
        }
        for (size_t i = 0; i + 1 < pts.size() && m_boltSegs.size() / 8 < kBoltMaxSegments; ++i) {
            const float t = float(i) / float(pts.size() - 1);
            const float seg[8] = {pts[i].x, pts[i].y, pts[i].z, width, pts[i + 1].x, pts[i + 1].y, pts[i + 1].z,
                                  bright * (1.0f - 0.35f * t)};
            m_boltSegs.insert(m_boltSegs.end(), seg, seg + 8);
        }
        return pts;
    };
    const std::vector<P> main = channel({top[0], top[1], top[2]}, {bottom[0], bottom[1], bottom[2]}, 7, 0.18f, 0.6f, 1.0f);
    const int branches = 3 + int(StrikeHash(seed, 31) * 4.0f);
    for (int k = 0; k < branches; ++k) {
        const P from = main[size_t((0.1f + 0.6f * StrikeHash(seed, 40 + uint32_t(k))) * float(main.size() - 1))];
        const float drop = (from.y - bottom[1]) * (0.2f + 0.3f * StrikeHash(seed, 50 + uint32_t(k)));
        const float ang = 6.2831853f * StrikeHash(seed, 60 + uint32_t(k));
        const P to = {from.x + std::cos(ang) * drop * 0.8f, from.y - drop, from.z + std::sin(ang) * drop * 0.8f};
        channel(from, to, 5, 0.22f, 0.3f, 0.45f);
    }
}

// Once a frame (BeginFrame): the game's glow seen last frame - a new strike where it flares up.
void Device::UpdateLightning()
{
    const float b = m_glowSeen, prev = m_glowLast;
    m_glowLast = b;
    m_glowSeen = 0.0f;
    const double now = m_frameClock;
    const float dt = m_strikeClock < 0.0 ? 0.0f : float(std::clamp(now - m_strikeClock, 0.0, 0.25));
    m_strikeClock = now;
    if (m_weatherMode < 0.5f) UpdateHeatLightning();
    if (m_weatherMode > 0.5f && m_weatherMode < 3.5f) return;
    if (m_lightning <= 0.0f || !m_weatherParams.enable)
        return;
    // A forced thunderstorm (RVK_StormForce): strikes of our own, at random (RVK_StrikeRate a minute as the storm
    // stands at full strength), anywhere from near to far round the camera, from the cloud base.
    const WeatherParams& P = m_weatherParams;
    const auto selected = SelectWeather(m_weatherMode, m_weatherAmount);
    const float forcedStorm = selected.forced ? selected.storm : P.stormForce;
    if (forcedStorm > 0.0f && P.strikeRate > 0.0f && dt > 0.0f && m_frameEyeValid && !m_indoors) {
        const uint32_t seed = uint32_t(m_frameNumber) * 747796405u + 2891336453u;
        const float chance = 1.0f - std::exp(-P.strikeRate / 60.0f * std::min(m_storm, 1.0f) * dt);
        if (StrikeHash(seed, 11) < chance && now - m_flashStart > 0.8) {
            const float angle = 6.2831853f * StrikeHash(seed, 12);
            const float dist = 60.0f + 340.0f * StrikeHash(seed, 13) * StrikeHash(seed, 14);   // (more near than far)
            const float pos[3] = {m_frameEye[0] + dist * std::cos(angle), m_frameEye[1] + 60.0f + 60.0f * StrikeHash(seed, 15),
                                  m_frameEye[2] + dist * std::sin(angle)};
            TriggerLightning(pos);
            Log("lightning: a strike at %.0f %.0f %.0f (forced storm, %.0f units off)", double(pos[0]), double(pos[1]),
                double(pos[2]), double(dist));
            return;
        }
    }
    if (b > 0.04f && b > prev * 1.6f + 0.02f && m_frameClock - m_flashStart > 0.6) {
        TriggerLightning(m_glowPos);
        m_lastGameStrike = now;                  // (a storm's sky: RenderRain)
        m_strikeHeat += 1.0f;
        Log("lightning: a strike at %.0f %.0f %.0f (the game's glow %.2f)", double(m_glowPos[0]), double(m_glowPos[1]),
            double(m_glowPos[2]), double(b));
    }
}

void Device::Lightning(float flash[4], float view[4], float proj[4], float world[4]) const
{
    for (int i = 0; i < 4; ++i) flash[i] = view[i] = proj[i] = world[i] = 0.0f;
    float f = m_lightning > 0.0f ? FlashEnvelope(m_frameClock - m_flashStart, m_flashSeed) * m_lightning : 0.0f;
    // (No strike now: a heat-lightning flash far off - only its own light, w, round it: the clouds there, the sky
    // towards it; no light everywhere, rgb - nothing lit near, the land, the rain, the water's sky.)
    const bool distant = f <= 1e-3f;
    if (distant)
        f = m_heatGain > 0.0f ? FlashEnvelope(m_frameClock - m_heatStart, m_heatSeed) * m_heatGain : 0.0f;
    if (f <= 1e-3f || !m_aoProjValid)
        return;
    const float* at = distant ? m_heatPos : m_flashPos;
    for (int i = 0; i < 3; ++i) flash[i] = distant ? 0.0f : kFlashLight[i] * f;
    flash[3] = 2.5f * f;
    const auto& v = m_aoView.m;                  // world -> view (row vectors)
    float p[3];
    for (int i = 0; i < 3; ++i)
        p[i] = at[0] * v[0][i] + at[1] * v[1][i] + at[2] * v[2][i] + v[3][i];
    const float l = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (l > 1e-3f)
        for (int i = 0; i < 3; ++i) view[i] = p[i] / l;
    view[3] = l;
    proj[0] = m_aoProj.m[0][0];
    proj[1] = m_aoProj.m[1][1];
    proj[2] = m_aoProj.m[2][2];
    proj[3] = m_aoProj.m[3][2];
    for (int i = 0; i < 3; ++i) world[i] = at[i];
}

// Heat lightning (docs/weather-events-plan.md): on some warm, dry nights (no rain here, no storm overhead; the clock's
// 90-minute knots, about a third of nights at RVK_HeatFlash 1) a storm too far off to hear flickers in the clouds over
// the horizon - flashes inside the cloud 4-12 km away, in one quarter of the sky for the night, every few seconds in
// bursts, each a stroke and its return strokes (FlashEnvelope), dimmer than a strike. No bolt, no light here: the
// flash's own, round it (Lightning: w, not rgb).
void Device::UpdateHeatLightning()
{
    const double now = m_frameClock;
    const double t = SkyClock();
    const int64_t night = int64_t(std::floor(t / 5400.0));
    const uint32_t key = uint32_t(night) * 2654435761u ^ 0x5bd1e995u;
    const float setting = std::clamp(m_heatFlash, 0.0f, 2.0f);
    const float chance = 0.33f * setting;
    const float tonight = setting > 0.0f && (m_heatForce || StrikeHash(key, 41) < chance) ? 1.0f : 0.0f;
    const float dark = m_cond.heatNight;
    const float dry = (1.0f - std::clamp((m_rain - 0.05f) / 0.15f, 0.0f, 1.0f)) * (1.0f - StormSky());
    const float level = tonight * dark * dry * (m_frameEyeValid && !m_indoors ? 1.0f : 0.0f);
    if ((level > 0.2f) != (m_heatTonight > 0.2f))
        Log("heat lightning: %s (night %lld, towards %.0f degrees)", level > 0.2f ? "tonight" : "over",
            static_cast<long long>(night), double(StrikeHash(key, 43) * 360.0f));
    m_heatTonight = level;
    if (FlashEnvelope(now - m_heatStart, m_heatSeed) <= 1e-3f)
        m_heatGain = 0.0f;
    if (level <= 0.2f || now < m_heatNext)
        return;
    // The next flash: in bursts - mostly a few seconds apart, now and then a pause of half a minute.
    const uint32_t seed = ++m_flashCount * 2246822519u;
    const float u = std::max(StrikeHash(seed, 51), 1e-3f);
    m_heatNext = now + (StrikeHash(seed, 52) < 0.15f ? 15.0 + 25.0 * StrikeHash(seed, 53) : -std::log(u) * 4.0 + 0.4);
    const float az = 6.2831853f * StrikeHash(key, 43) + (StrikeHash(seed, 54) - 0.5f) * 1.4f;
    const float dist = 4000.0f + 8000.0f * StrikeHash(seed, 55);
    const float base = m_cloudBase > 1.0f ? m_cloudBase : m_frameEye[1] + 900.0f;
    m_heatPos[0] = m_frameEye[0] + dist * std::cos(az);
    m_heatPos[1] = base + 200.0f + 900.0f * StrikeHash(seed, 56);
    m_heatPos[2] = m_frameEye[2] + dist * std::sin(az);
    m_heatStart = now;
    m_heatSeed = seed;
    m_heatGain = (0.25f + 0.5f * StrikeHash(seed, 57)) * setting * level;
}

// A thunderstorm's green cast (the game's storms: much of the air green - the user): its clouds and its rain mist
// tinted towards a green-grey as it rains, its brightness kept (unit luma).
void Device::StormGreen(float out[3]) const
{
    const float k = std::clamp(m_stormGreen, 0.0f, 1.0f) * StormSky();
    const float green[3] = {1.01f, 1.063f, 0.638f};   // (yellow-green - the user: 0.95, 1, 0.6 at unit luma)
    for (int i = 0; i < 3; ++i) out[i] = 1.0f + (green[i] - 1.0f) * k;
}

// How much a thunderstorm hides the sun from the land (0..1): with the rain (eased), x RVK_StormDark x RVK_Darkness's
// share (darkness.cpp) - the user: the land lit as on a fair day under a storm sky, sharp shadows and all.
float Device::StormOvercast() const
{
    if (!m_weatherParams.enable)
        return 0.0f;
    return std::clamp(StormFull() * std::max(m_stormDark, 0.0f) * m_dark.storm, 0.0f, 1.0f);
}

float Device::StormDeck() const { return Smoothstep(0.1f, 0.7f, StormSky()); }
float Device::StormFull() const { return Smoothstep(0.05f, 0.6f, StormSky()); }
float Device::ClearSky() const { return (1.0f - 0.7f * Smoothstep(0.55f, 0.95f, CloudCover())) * (1.0f - StormSky()); }

// A colour of the air in a thunderstorm turned its dark yellow-green, its brightness kept (a little darker): the game's
// fog, its clouds' colours and our haze - in a zone with a teal fog the far land, the game's puffs and the clouds'
// horizon stood teal under a dark green storm sky (the user). (RVK_StormGreen x how hard it rains; none without rain.)
void Device::StormHue(float rgb[3]) const
{
    if (!m_weatherParams.enable || m_stormSky <= 0.0f || m_stormGreen <= 0.0f)
        return;
    const float k = std::clamp(m_stormGreen, 0.0f, 1.0f) * StormFull();
    const float green[3] = {1.01f, 1.063f, 0.638f};   // (unit luma: as StormGreen)
    const float l = 0.3f * rgb[0] + 0.59f * rgb[1] + 0.11f * rgb[2];
    for (int i = 0; i < 3; ++i) {
        const float target = l * green[i] * (1.0f - 0.3f * k);
        rgb[i] += (target - rgb[i]) * std::min(1.4f * k, 1.0f);
    }
}

// The air's colour under a thunderstorm (the game's fog, the water's, the clouds' horizon haze, the rain mist): its
// hue as above, and dimmed as the storm hides the sun - the clouds go to about a sixth of their light in a storm, the
// fog only to 0.7, and the far land (fog from the eye in most zones: wholly the fog's colour there) stood pale under
// a black-green sky (user, 2026-10-18). With RVK_StormDark, and without rain none.
void Device::StormAirColour(float rgb[3]) const
{
    StormHue(rgb);
    const float dim = StormAirDim();
    for (int i = 0; i < 3; ++i) rgb[i] *= dim;
}

// (0.3 in a full storm: with the hue's own 0.7, about a fifth of the game's fog - the storm sky's own brightness at
// the horizon, so the far land meets it; at 0.45 fogged land stood half as bright again as the sky over it - user
// dump 2026-10-18.)
float Device::StormAirDim() const
{
    return 1.0f - 0.7f * StormOvercast();
}

// The light of the sky under a thunderstorm (0.5 .. 1): the game's lighting holds a clear day's sky - the ground's
// baked light, the global ambient on things and grass - and the storm took only the sun's part of it: the land stayed
// lit by a clear sky under a black-green one (user, 2026-10-18). Half of it at a full storm, with RVK_StormDark.
// (The ground's share in the shaders: ffp_main FlatShade, grass.vert - FL.rainNear.y, the same overcast.)
float Device::StormSkyLight() const
{
    return 1.0f - 0.5f * StormOvercast();
}

}  // namespace rvk
