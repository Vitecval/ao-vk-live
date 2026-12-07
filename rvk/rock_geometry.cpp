#include "internal.h"
#include "material_profiles.h"
#include "fractured_rock.h"
#include <filesystem>
#include <fstream>
#include <array>
#include <cmath>
#include <chrono>
#include <future>
namespace rvk {
// Legacy RVK_RockShape values cannot enable geometry changes. A locally installed
// fractured-rock pack opts compatible natural objects into the preview below.
bool Device::RockShapeDraw(uint32_t,uint32_t,const detail::FvfLayout&,const void*,uint32_t,const uint16_t*,uint32_t,
                          detail::DrawTransform&,VkBuffer&,VkDeviceSize&,VkDeviceSize&){return false;}

bool Device::DrawCliffPreview(uint32_t primitive,uint32_t fvf,const void* vertices,uint32_t vertexCount,
                              const uint16_t* indices,uint32_t indexCount)
{
    const auto* tex=m_textures[0];
    if(m_cliffPreviewDrawing || !tex || (tex->m_rdbId!=202640 && !materials::NaturalRock(tex->m_rdbType,tex->m_rdbId) && (tex->m_worldMaterial>>24)!=7) ||
       (tex->m_rdbType!=1010004 && tex->m_rdbType!=1010016 && tex->m_rdbType!=1010017) ||
       m_external || m_drawSkin || m_drawGpu ||
       m_native.drawing || !m_scenePhase || m_loginScene>.5f || !m_drawMesh || !m_drawMesh->geo ||
       !vertices || !indices || !vertexCount ||
       VisualKind(m_drawVisualKind)==VisualKind::Character || VisualKind(m_drawVisualKind)==VisualKind::CharacterPart ||
       (m_rs[d3d::RS_ALPHABLENDENABLE] && !tex->m_opaque)) {
        if(m_dumpFile && tex && materials::NaturalRock(tex->m_rdbType,tex->m_rdbId))
            std::fprintf(m_dumpFile,"# Rock eligibility: %u:%u; recursive %u external %u skin %u gpu %u native %u scene %u login %.1f mesh %u geometry %llu vertices %u indices %u opaque %u\n",tex->m_rdbType,tex->m_rdbId,unsigned(m_cliffPreviewDrawing),unsigned(m_external),unsigned(m_drawSkin),unsigned(m_drawGpu),unsigned(m_native.drawing),unsigned(m_scenePhase),m_loginScene,unsigned(m_drawMesh!=nullptr),(unsigned long long)(m_drawMesh?m_drawMesh->geo:0),unsigned(vertices!=nullptr),unsigned(indices!=nullptr),unsigned(tex->m_opaque));
        return false;
    }
    const auto layout=detail::DecodeFvf(fvf);
    if(layout.offset[0]<0 || layout.offset[1]<0 || layout.offset[4]<0)return false;
    const char* overridePath=std::getenv("RANDYVK_CLIFF_PREVIEW_DIR");
    const auto parent=std::filesystem::path(m_treePreviewDirectory).parent_path();
    static thread_local std::filesystem::path selectedParent,selectedDirectory;
    if(selectedDirectory.empty() || selectedParent!=parent){
        selectedParent=parent;const auto broad=parent/"fractured-rocks-preview";
        selectedDirectory=std::filesystem::exists(broad/"fractured-rocks.json")?broad:parent/"cliff-202640-preview";
    }
    const auto directory=overridePath?std::filesystem::path(overridePath):selectedDirectory;
    struct Vertex {float p[3],n[3];uint32_t colour;float uv[2];};
    struct Colour {uint32_t source[3];float weight[3];};
    struct Built {rocks::fractured::Mesh mesh;double ms=0;};
    struct Asset {std::vector<Vertex> v;std::vector<uint16_t> ix;std::vector<Colour> colours;
        std::shared_ptr<const std::vector<uint8_t>> gpuVertices,gpuIndices;
        std::future<Built> pending;
        uint64_t used=0,colourHash=0,retryAfter=0;double born=0;size_t bytes=0;bool ready=false;uint32_t zone=0,blocks=0,sourceComponents=0,components=0;};
    struct Cache {std::filesystem::path path;std::unordered_map<uint64_t,Asset> assets;size_t bytes=0;bool fractured=false;
        uint64_t buildFrame=0,totalBuilds=0,evictions=0;unsigned builds=0,pending=0;double buildMs=0;};
    static thread_local Cache cache;
    if(cache.path!=directory){cache=Cache{};cache.path=directory;cache.fractured=std::filesystem::exists(directory/"fractured-rocks.json");}
    if(!cache.fractured && tex->m_rdbId!=202640){if(m_dumpFile)std::fprintf(m_dumpFile,"# Rock preparation unavailable: fractured pack marker missing at %s\n",directory.string().c_str());return false;}
    if(!cache.fractured && primitive!=d3d::TriangleList)return false;
    const uint64_t geo=m_drawMesh->geo;
    UpdateFrameEye();if(!m_frameEyeValid)return false;
    float centre[3],extent[3];DrawWorldBox(centre,extent);float d2=0;
    for(int k=0;k<3;++k){const float d=std::max(0.f,std::abs(centre[k]-m_frameEye[k])-extent[k]);d2+=d*d;}
    const float range=std::sqrt(d2),t=std::clamp((range-(cache.fractured?48.f:80.f))/(cache.fractured?48.f:40.f),0.f,1.f);
    // Keep the approved cut-stone shape at every distance. Unrelated coarse
    // polyhedra changed the silhouette and left visible screen-door holes.
    float weight=m_hdr && m_pixelLighting && m_enhancedRocks>0 && m_rockGeometry>.5f ? (cache.fractured?1.f:1.f-t*t*(3.f-2.f*t)):0.f;
    auto drawOriginal=[&]{
        // Disabled and distant rocks do no generation or cache work. Still mark
        // the original LOD so retained shadows retire any previous outcrops.
        const auto identity=m_treeDrawIdentity;const auto lod=m_treeDrawLod;
        float blend[4];std::memcpy(blend,m_treeBlend,sizeof(blend));
        m_cliffPreviewDrawing=true;m_treeDrawIdentity=detail::HashBytes(&m_world,sizeof(m_world),geo^0x434c494646323032ull);
        m_treeDrawLod=1;m_treeBlend[0]=0;m_treeBlend[1]=1;m_treeBlend[3]=0;
        auto restore=[&]{m_cliffPreviewDrawing=false;m_treeDrawIdentity=identity;m_treeDrawLod=lod;std::memcpy(m_treeBlend,blend,sizeof(blend));};
        try{Draw(primitive,fvf,vertices,vertexCount,indices,indexCount);}catch(...){restore();throw;}
        restore();return true;
    };
    if(!m_hdr || !m_pixelLighting || m_enhancedRocks<=0 || m_rockGeometry<=.5f || (!cache.fractured && weight<=.001f))return drawOriginal();
    size_t limit=cache.fractured?64u*1024u*1024u:32u*1024u*1024u;
    const char* testModules=std::getenv("RANDYVK_TEST_MODULES");
    const char* testBudget=std::getenv("AOVK_TEST_ROCK_CACHE_MB");
    if(cache.fractured && testModules && std::strcmp(testModules,"1")==0 && testBudget)
        limit=size_t(std::clamp(std::atoi(testBudget),1,64))*1024u*1024u;
    auto makeRoom=[&](size_t wanted,const Asset* keep,bool addEntry) {
        if(wanted>limit)return false;
        while(cache.bytes>limit-wanted || (addEntry && cache.assets.size()>=1024u)) {
            auto old=cache.assets.end();
            for(auto p=cache.assets.begin();p!=cache.assets.end();++p) {
                const auto& a=p->second;
                if(&a==keep || a.pending.valid())continue;
                if(a.zone==m_skyPlayfield && a.used+60>=m_frameNumber)continue;
                if(old==cache.assets.end() ||
                   (a.zone!=m_skyPlayfield && old->second.zone==m_skyPlayfield) ||
                   ((a.zone!=m_skyPlayfield)==(old->second.zone!=m_skyPlayfield) && a.used<old->second.used))old=p;
            }
            if(old==cache.assets.end())return false;
            cache.bytes-=old->second.bytes;cache.assets.erase(old);++cache.evictions;
        }
        return true;
    };
    const int32_t placement[3]={int32_t(std::round(m_world.m[3][0]*4)),int32_t(std::round(m_world.m[3][1]*4)),int32_t(std::round(m_world.m[3][2]*4))};
    // Visual pointers can change when AO recreates culled objects. Position is
    // stable across a camera turn, so returning rocks reuse the same variant.
    const uint64_t site=detail::HashBytes(placement,sizeof(placement),geo);
    const uint32_t variant=uint32_t(detail::HashBytes(&site,sizeof(site),geo)&7u);
    float scale=0;for(int i=0;i<3;++i)scale+=std::sqrt(m_world.m[i][0]*m_world.m[i][0]+m_world.m[i][1]*m_world.m[i][1]+m_world.m[i][2]*m_world.m[i][2])/3.f;
    auto up=rocks::clusters::unit({m_world.m[0][1],m_world.m[1][1],m_world.m[2][1]});
    const int32_t shape[5]={int32_t(std::round(scale*32)),int32_t(std::round(up.x*32)),int32_t(std::round(up.y*32)),int32_t(std::round(up.z*32)),int32_t(variant)};
    const uint64_t shapeKey=cache.fractured?detail::HashBytes(shape,sizeof(shape),geo):geo;
    auto complete=[&](Asset& asset){
        if(!asset.pending.valid() || asset.pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        Built built;try{built=asset.pending.get();}catch(const std::exception& e){Log("rock detail build unavailable: %s",e.what());}
        --cache.pending;cache.bytes-=asset.bytes;asset.bytes=0;
        auto& mesh=built.mesh;
        if(mesh.vertices.empty() || !mesh.blocks)return;
        const size_t bytes=mesh.vertices.size()*(2*sizeof(Vertex)+sizeof(Colour))+mesh.indices.size()*4;
        if(!makeRoom(bytes,&asset,false)){asset.retryAfter=m_frameNumber+30;return;}
        asset.v.resize(mesh.vertices.size());asset.colours.resize(mesh.colours.size());
        static_assert(sizeof(Vertex)==sizeof(rocks::clusters::Vertex) && sizeof(Colour)==sizeof(rocks::fractured::Colour));
        std::memcpy(asset.v.data(),mesh.vertices.data(),asset.v.size()*sizeof(Vertex));
        std::memcpy(asset.colours.data(),mesh.colours.data(),asset.colours.size()*sizeof(Colour));
        asset.ix=std::move(mesh.indices);asset.blocks=mesh.blocks;asset.sourceComponents=mesh.sourceComponents;asset.components=mesh.components;
        asset.bytes=bytes;cache.bytes+=bytes;asset.ready=true;asset.born=SwayClock();
    };
    if(cache.buildFrame!=m_frameNumber){
        cache.buildFrame=m_frameNumber;cache.builds=0;cache.buildMs=0;
        // Completed offscreen jobs must also be collected, otherwise they could
        // occupy the worker slots until the camera faces those objects again.
        for(auto& [key,asset]:cache.assets)complete(asset);
    }
    auto getAsset=[&](bool distant)->Asset* {
    const uint64_t assetKey=cache.fractured?detail::HashBytes(&distant,sizeof(distant),shapeKey):shapeKey;
    auto it=cache.assets.find(assetKey);
    if(it!=cache.assets.end() && !it->second.ready && !it->second.pending.valid() &&
       it->second.retryAfter && m_frameNumber>=it->second.retryAfter) {
        cache.bytes-=it->second.bytes;cache.assets.erase(it);it=cache.assets.end();
    }
    if(it==cache.assets.end()) {
        // Cache misses must not turn a dense new playfield into a single long
        // render-thread stall. Original geometry remains available immediately.
        if(cache.fractured && (cache.builds>=2 || cache.pending>=2))return nullptr;
        if(cache.fractured && !makeRoom(0,nullptr,true))return nullptr;
        while(!cache.fractured && !cache.assets.empty() && (cache.bytes>limit || cache.assets.size()>=128u)){
            auto old=cache.assets.end();for(auto p=cache.assets.begin();p!=cache.assets.end();++p)if(!p->second.pending.valid() && (old==cache.assets.end() || p->second.used<old->second.used))old=p;
            if(old==cache.assets.end() || (cache.fractured && old->second.used+600>=m_frameNumber))return nullptr;
            cache.bytes-=old->second.bytes;cache.assets.erase(old);++cache.evictions;
        }
        Asset asset;asset.born=SwayClock();asset.zone=m_skyPlayfield;
        if(cache.fractured){
            const auto started=std::chrono::steady_clock::now();
            std::vector<uint8_t> input(static_cast<const uint8_t*>(vertices),static_cast<const uint8_t*>(vertices)+size_t(vertexCount)*layout.stride);
            std::vector<uint16_t> inputIndices(indices,indices+indexCount);
            asset.bytes=input.size()+inputIndices.size()*2;
            if(!makeRoom(asset.bytes,nullptr,true))return nullptr;
            rocks::fractured::Source source{nullptr,nullptr,vertexCount,indexCount,layout.stride,uint32_t(layout.offset[0]),layout.offset[1],layout.offset[4],primitive,uint32_t(geo)^variant*7919u,scale,up,distant};
            source.triangleBudget=2000;
            try{asset.pending=std::async(std::launch::async,[source,input=std::move(input),inputIndices=std::move(inputIndices)]() mutable {
                const auto begin=std::chrono::steady_clock::now();source.vertices=input.data();source.indices=inputIndices.data();
                auto mesh=rocks::fractured::Build(source);return Built{std::move(mesh),std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()};
            });}catch(const std::exception&){return nullptr;}
            cache.bytes+=asset.bytes;++cache.pending;++cache.builds;++cache.totalBuilds;
            cache.buildMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        }else{
        char name[48];std::snprintf(name,sizeof(name),"%016llx.rkc",static_cast<unsigned long long>(geo));
        std::ifstream in(directory/name,std::ios::binary);char magic[8]{};uint64_t source=0;uint32_t counts[4]{};
        bool valid=bool(in.read(magic,8)) && std::memcmp(magic,"RKCLF01\0",8)==0 &&
            bool(in.read(reinterpret_cast<char*>(&source),8)) && source==geo &&
            bool(in.read(reinterpret_cast<char*>(counts),16)) && counts[0]==vertexCount && counts[1]>0 && counts[1]<=65000 &&
            counts[2]>0 && counts[2]<=120000 && counts[2]%3==0 && counts[3]==202640;
        if(valid){
            asset.v.resize(counts[1]);asset.ix.resize(counts[2]);asset.colours.resize(counts[1]);
            valid=bool(in.read(reinterpret_cast<char*>(asset.v.data()),asset.v.size()*sizeof(Vertex))) &&
                bool(in.read(reinterpret_cast<char*>(asset.ix.data()),asset.ix.size()*2)) &&
                bool(in.read(reinterpret_cast<char*>(asset.colours.data()),asset.colours.size()*sizeof(Colour)));
            for(const auto& v:asset.v)for(float f:{v.p[0],v.p[1],v.p[2],v.n[0],v.n[1],v.n[2],v.uv[0],v.uv[1]})valid=valid&&std::isfinite(f)&&std::abs(f)<1e6f;
            for(auto i:asset.ix)valid=valid&&i<asset.v.size();
            for(const auto& c:asset.colours){float sum=0;for(int k=0;k<3;++k){valid=valid&&c.source[k]<vertexCount&&std::isfinite(c.weight[k])&&c.weight[k]>=0&&c.weight[k]<=1;sum+=c.weight[k];}valid=valid&&std::abs(sum-1.f)<.001f;}
        }
        if(!valid)asset=Asset{};else asset.ready=true;
        }
        if(asset.ready){
            // Include the immutable upload snapshots in the CPU cache budget.
            asset.bytes=asset.v.size()*(2*sizeof(Vertex)+sizeof(Colour))+asset.ix.size()*4;
            while(!cache.assets.empty() && cache.bytes+asset.bytes>limit){
                auto old=std::min_element(cache.assets.begin(),cache.assets.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
                if(cache.fractured && old->second.used+600>=m_frameNumber)return nullptr;
                cache.bytes-=old->second.bytes;cache.assets.erase(old);
            }
            cache.bytes+=asset.bytes;
        }
        asset.used=m_frameNumber;it=cache.assets.emplace(assetKey,std::move(asset)).first;
    }
    auto& asset=it->second;asset.used=m_frameNumber;asset.zone=m_skyPlayfield;return asset.ready?&asset:nullptr;
    };
    Asset* fine=weight>.001f?getAsset(false):nullptr;
    auto arrived=[&](const Asset* asset){if(!asset)return 0.f;if(!cache.fractured)return 1.f;
        const float t=std::clamp(float((SwayClock()-asset->born)/.5),0.f,1.f);return t*t*(3.f-2.f*t);};
    const float fineWeight=weight*arrived(fine);
    const float originalWeight=std::max(0.f,1.f-fineWeight);
    if(m_dumpFile)std::fprintf(m_dumpFile,"# Rock preparation: %u:%u; ready %u; cache %zu shapes %zu bytes; pending %u; evictions %llu; pack %s; zone %u\n",tex->m_rdbType,tex->m_rdbId,unsigned(fine!=nullptr),cache.assets.size(),cache.bytes,cache.pending,(unsigned long long)cache.evictions,directory.string().c_str(),m_skyPlayfield);
    if(originalWeight>=.999f)return drawOriginal();
    uint64_t colourHash=1;
    if(layout.offset[2]>=0)for(uint32_t j=0;j<vertexCount;++j){uint32_t colour;std::memcpy(&colour,static_cast<const uint8_t*>(vertices)+size_t(j)*layout.stride+layout.offset[2],4);colourHash=(colourHash^colour)*1099511628211ull;}
    auto prepare=[&](Asset& asset){
    const bool changed=asset.colourHash!=colourHash;
    if(changed && layout.offset[2]>=0)for(size_t j=0;j<asset.v.size();++j){
        uint32_t colour=0xffffffff;
        if(layout.offset[2]>=0){
            colour=0;uint32_t original[3];const auto& c=asset.colours[j];
            for(int k=0;k<3;++k)std::memcpy(&original[k],static_cast<const uint8_t*>(vertices)+size_t(c.source[k])*layout.stride+layout.offset[2],4);
            for(unsigned shift=0;shift<32;shift+=8){float value=0;for(int k=0;k<3;++k)value+=float((original[k]>>shift)&255u)*c.weight[k];colour|=uint32_t(std::clamp(value+.5f,0.f,255.f))<<shift;}
        }
        asset.v[j].colour=colour;
    }
    asset.colourHash=colourHash;
    if(changed || !asset.gpuVertices){
        const auto* data=reinterpret_cast<const uint8_t*>(asset.v.data());
        asset.gpuVertices=std::make_shared<const std::vector<uint8_t>>(data,data+asset.v.size()*sizeof(Vertex));
    }
    if(!asset.gpuIndices){const auto* data=reinterpret_cast<const uint8_t*>(asset.ix.data());asset.gpuIndices=std::make_shared<const std::vector<uint8_t>>(data,data+asset.ix.size()*2);}
    return changed;
    };
    const auto slot=m_drawSlot;const auto buffer=m_drawStaticBuffer,indexBuffer=m_drawStaticIndexBuffer;const auto serial=m_drawStaticSerial;
    const auto offset=m_drawStaticOffset,indexOffset=m_drawStaticIndexOffset;
    const auto identity=m_treeDrawIdentity;const auto lod=m_treeDrawLod;const bool mayDiscard=m_drawMayDiscard,fractured=m_cliffPreviewFractured;
    float blend[4];std::memcpy(blend,m_treeBlend,sizeof(blend));
    auto restore=[&]{m_cliffPreviewDrawing=false;m_drawSlot=slot;m_drawStaticBuffer=buffer;m_drawStaticIndexBuffer=indexBuffer;m_drawStaticSerial=serial;
        m_drawStaticOffset=offset;m_drawStaticIndexOffset=indexOffset;
        m_cliffPreviewFractured=fractured;
        m_treeDrawIdentity=identity;m_treeDrawLod=lod;m_drawMayDiscard=mayDiscard;std::memcpy(m_treeBlend,blend,sizeof(blend));};
    m_cliffPreviewDrawing=true;m_cliffPreviewFractured=cache.fractured;
    m_treeDrawIdentity=detail::HashBytes(&m_world,sizeof(m_world),geo^0x434c494646323032ull);
    m_treeBlend[2]=float(m_treeDrawIdentity&1023u)/1024.f;
    m_treeBlend[3]=fineWeight>.001f && fineWeight<.999f?1.f:0.f;
    auto drawAsset=[&](Asset* pointer,uint32_t level,float low,float high){
        if(!pointer || high-low<=.001f)return;
        auto& asset=*pointer;const bool changed=prepare(asset);
        m_drawSlot=nullptr;m_drawStaticBuffer=m_drawStaticIndexBuffer=VK_NULL_HANDLE;m_drawStaticSerial=0;
        m_treeDrawLod=level;m_treeBlend[0]=low;m_treeBlend[1]=high;
        if(m_dumpFile)std::fprintf(m_dumpFile,"# Cliff preview: %u:%u %016llx, %zu triangles; range %.1f; weight %.4f; cache %zu bytes; original joins pinned\n",tex->m_rdbType,tex->m_rdbId,static_cast<unsigned long long>(geo),asset.ix.size()/3,range,high-low,cache.bytes);
        if(m_dumpFile && cache.fractured)std::fprintf(m_dumpFile,"# Fractured rock: %u:%u; blocks %u; triangles %zu; variant %u; alpha-blended opaque %u; cache %zu / %zu bytes; level shared detail\n",tex->m_rdbType,tex->m_rdbId,asset.blocks,asset.ix.size()/3,variant,unsigned(m_rs[d3d::RS_ALPHABLENDENABLE]!=0),cache.bytes,limit);
        if(m_dumpFile && cache.fractured)std::fprintf(m_dumpFile,"# Fractured rock uploads: immutable shared snapshots; new colours %u; builds this frame %u (%.3f ms)\n",unsigned(changed),cache.builds,cache.buildMs);
        if(m_dumpFile && cache.fractured)std::fprintf(m_dumpFile,"# Rock cache: %zu shapes; %u pending workers; %llu total builds; %llu evictions; 2000 triangle refinement budget; stable placement variants\n",cache.assets.size(),cache.pending,static_cast<unsigned long long>(cache.totalBuilds),static_cast<unsigned long long>(cache.evictions));
        if(m_dumpFile && cache.fractured)std::fprintf(m_dumpFile,"# Continuous rock surface: original components %u; rendered components %u; detached additions 0\n",asset.sourceComponents,asset.components);
        DrawSharedIndexed(d3d::TriangleList,d3d::FVF_XYZ|d3d::FVF_NORMAL|d3d::FVF_DIFFUSE|(1u<<8),asset.gpuVertices,0,uint32_t(asset.v.size()),asset.gpuIndices,uint32_t(asset.ix.size()));
    };
    try {
        if(originalWeight>.001f){m_treeDrawLod=1;m_treeBlend[0]=0;m_treeBlend[1]=originalWeight;Draw(primitive,fvf,vertices,vertexCount,indices,indexCount);}
        drawAsset(fine,cache.fractured?2:0,originalWeight,1.f);
    }catch(...){restore();throw;}
    restore();return true;
}
}
