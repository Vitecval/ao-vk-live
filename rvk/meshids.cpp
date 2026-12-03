// Mesh ids: which of the game's static meshes a draw is. ao-assets hashes every static mesh piece's geometry in
// rdb.db (aoassets/meshhash.py) into <client>/randy-vk/mesh-ids.bin; the same hash of a drawn piece (mesh_id.h, once
// per mesh: MeshInfo) finds the pieces it can be. A piece's geometry alone is often shared by several meshes (AO reuses
// pieces), so the meshes a game object (its visual) can be are those holding every piece it draws: the object's draws
// narrow it down (NoteMeshPiece; settled when the next object starts drawing).
//
// mesh-ids.bin (little-endian): "AOMESHID", u32 version 1, u32 entries, u32 names' bytes; the entries sorted by geo:
// u64 geo, u64 raw, u32 type, u32 id, u16 piece, u16 pieces, u32 name offset; then the names (UTF-8, NUL-terminated).
#include "internal.h"
#include "mesh_id.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <filesystem>
#include <fstream>
#include <cmath>

namespace rvk {

using namespace detail;

namespace {
// The sky's scenery: meshes the game flies far out over the cities (kilometres off, past the fog's end and the far
// plane) - drawn whole and hazed as the far sky rather than cut off and fogged into flat shapes.
const char* const kSkyScenery[] = {"scenery_spaceship"};

#pragma pack(push, 1)
struct FileEntry {
    uint64_t geo, raw;
    uint32_t type, id;
    uint16_t piece, pieces;
    uint32_t name;
};
#pragma pack(pop)
static_assert(sizeof(FileEntry) == 32, "mesh-ids.bin entry");
}  // namespace

bool Device::LoadMeshIds(const char* path)
{
    const char* previewDirectory=std::getenv("RANDYVK_TREE_PREVIEW_DIR");
    m_treePreviewDirectory=(previewDirectory?std::filesystem::path(previewDirectory):std::filesystem::path(path).parent_path()/"packs/ao-trees-083-preview").string();
    m_treePreviewWood.clear();m_treePreviewCanopy.clear();m_treePreviewLibrary=false;
    {
        std::ifstream in(std::filesystem::path(m_treePreviewDirectory)/"tree-library.bin",std::ios::binary);
        char magic[8];uint32_t count=0;
        bool valid=bool(in.read(magic,8))&&std::memcmp(magic,"RVT083I1",8)==0&&bool(in.read(reinterpret_cast<char*>(&count),4))&&count>0&&count<32768;
        for(uint32_t i=0;valid&&i<count;++i){
            uint64_t geo=0;uint32_t entry[4]{};
            valid=bool(in.read(reinterpret_cast<char*>(&geo),8))&&bool(in.read(reinterpret_cast<char*>(entry),16))&&geo&&entry[2]<=1&&entry[3]>0&&entry[3]<65536;
            if(valid)(entry[2]?m_treePreviewCanopy:m_treePreviewWood).insert(geo);
        }
        m_treePreviewLibrary=valid;
        if(!valid){m_treePreviewWood.clear();m_treePreviewCanopy.clear();m_treePreviewWood.insert(0xcc6369a9b33cf527ull);}
        else Log("tree preview: %zu enhanced wood pieces, %zu canopy pieces; all detail levels",m_treePreviewWood.size(),m_treePreviewCanopy.size());
    }
    m_meshIds.clear();
    m_meshIdNames.clear();
    FILE* f = std::fopen(path, "rb");
    if (!f) {
        Log("mesh ids: no %s (ao-assets: python -m aoassets mesh-ids)", path);
        return false;
    }
    char magic[8];
    uint32_t head[3];
    bool ok = std::fread(magic, 1, 8, f) == 8 && std::memcmp(magic, "AOMESHID", 8) == 0 &&
              std::fread(head, 4, 3, f) == 3 && head[0] == 1;
    if (ok) {
        std::vector<FileEntry> entries(head[1]);
        m_meshIdNames.resize(head[2]);
        ok = std::fread(entries.data(), sizeof(FileEntry), entries.size(), f) == entries.size() &&
             std::fread(m_meshIdNames.data(), 1, m_meshIdNames.size(), f) == m_meshIdNames.size();
        m_meshIds.reserve(entries.size());
        for (const FileEntry& e : entries)
            m_meshIds.push_back({e.geo, e.raw, e.type, e.id, e.piece, e.pieces, e.name});
    }
    std::fclose(f);
    if (!ok || !std::is_sorted(m_meshIds.begin(), m_meshIds.end(),
                               [](const MeshIdEntry& a, const MeshIdEntry& b) { return a.geo < b.geo; })) {
        Log("mesh ids: %s is not a mesh-ids.bin (version 1, sorted)", path);
        m_meshIds.clear();
        m_meshIdNames.clear();
        return false;
    }
    Log("mesh ids: %zu static mesh pieces from %s", m_meshIds.size(), path);
    return true;
}

// Exact-identity tree library. CPU templates are shared by repeated instances,
// bounded in memory, and copied into the ordinary draw/shadow path at each LOD.
bool Device::DrawTreePreview(uint32_t primitive,uint32_t fvf,const void* vertices,uint32_t vertexCount,
                             const uint16_t* indices,uint32_t indexCount)
{
    if(m_treePreviewDrawing || !m_leaf.on || !m_leaf.own || !m_pixelLighting || m_external || m_drawSkin ||
       !m_drawMesh || !m_treePreviewWood.count(m_drawMesh->geo) || primitive!=d3d::TriangleList ||
       !vertices || !indices || !vertexCount || !indexCount)return false;
    struct Vertex {float p[3],n[3];uint32_t colour;float uv[2];};
    struct Level {std::vector<Vertex> vertices;std::vector<uint16_t> indices;std::vector<uint32_t> sourceColour;};
    struct Asset {bool ready=false;Level levels[3];uint64_t used=0;size_t bytes=0;};
    struct Transition {std::array<float,3> weights{};double clock=0;uint64_t frame=0;bool ready=false;};
    struct Cache {std::string path;std::unordered_map<uint64_t,Asset> assets;std::unordered_map<uint64_t,Transition> transitions;size_t bytes=0;};
    static thread_local Cache cache;
    if(cache.path!=m_treePreviewDirectory){cache=Cache{};cache.path=m_treePreviewDirectory;}
    const uint64_t geo=m_drawMesh->geo;
    auto it=cache.assets.find(geo);
    if(it==cache.assets.end()) {
        // No GPU object references these CPU templates. Least recently used
        // templates can be discarded immediately, without touching material caches.
        constexpr size_t limit=32u*1024u*1024u;
        while(cache.bytes>limit&&!cache.assets.empty()){
            auto oldest=std::min_element(cache.assets.begin(),cache.assets.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
            cache.bytes-=oldest->second.bytes;cache.assets.erase(oldest);
        }
        Asset asset;char filename[48];std::snprintf(filename,sizeof(filename),"trunks/%016llx.rvt",static_cast<unsigned long long>(geo));
        const auto path=std::filesystem::path(m_treePreviewDirectory)/(m_treePreviewLibrary?filename:"oak-wood.rvt");
        std::ifstream in(path,std::ios::binary);char magic[8]{};
        bool valid=bool(in.read(magic,8))&&(std::memcmp(magic,"RVT083W1",8)==0||std::memcmp(magic,"RVT083W2",8)==0);
        const bool colours=std::memcmp(magic,"RVT083W2",8)==0;
        for(auto& level:asset.levels) {
            uint32_t counts[2]{};valid=valid&&bool(in.read(reinterpret_cast<char*>(counts),8));
            if(!valid||counts[0]==0||counts[0]>65535||counts[1]<3||counts[1]>48000||counts[1]%3){valid=false;break;}
            level.vertices.resize(counts[0]);level.indices.resize(counts[1]);level.sourceColour.resize(counts[0]);
            valid=bool(in.read(reinterpret_cast<char*>(level.vertices.data()),level.vertices.size()*sizeof(Vertex)))&&
                  bool(in.read(reinterpret_cast<char*>(level.indices.data()),level.indices.size()*sizeof(uint16_t)));
            for(size_t j=0;j<level.vertices.size();++j){
                const auto& v=level.vertices[j];level.sourceColour[j]=colours?v.colour:0;
                valid=valid&&level.sourceColour[j]<vertexCount;
                for(float x:{v.p[0],v.p[1],v.p[2],v.n[0],v.n[1],v.n[2],v.uv[0],v.uv[1]})valid=valid&&std::isfinite(x)&&std::abs(x)<10000;
            }
            for(uint16_t i:level.indices)valid=valid&&i<level.vertices.size();
            asset.bytes+=level.vertices.size()*(sizeof(Vertex)+4)+level.indices.size()*2;
        }
        asset.ready=valid;asset.used=m_frameNumber;
        if(valid){cache.bytes+=asset.bytes;Log("tree preview: enhanced trunk %016llx (%zu CPU bytes)",static_cast<unsigned long long>(geo),asset.bytes);}
        else {asset=Asset{};Log("tree preview: missing or invalid %s; original mesh retained",path.string().c_str());}
        it=cache.assets.emplace(geo,std::move(asset)).first;
    }
    auto& asset=it->second;asset.used=m_frameNumber;if(!asset.ready)return false;
    float centre[3],extent[3];DrawWorldBox(centre,extent);
    float distance=0;for(int i=0;i<3;++i)distance+=(centre[i]-m_frameEye[i])*(centre[i]-m_frameEye[i]);
    const float range=std::sqrt(distance);
    auto smooth=[](float t){t=std::clamp(t,0.f,1.f);return t*t*(3.f-2.f*t);};
    std::array<float,3> weights{};
    if(!m_leaf.smooth)weights[range<35?0:range<90?1:2]=1.f;
    else if(range<28)weights[0]=1.f;
    else if(range<42){const float t=smooth((range-28)/14);weights={1-t,t,0};}
    else if(range<74)weights[1]=1.f;
    else if(range<106){const float t=smooth((range-74)/32);weights={0,1-t,t};}
    else weights[2]=1.f;
    const uint64_t identity=HashBytes(&m_world,sizeof(m_world),geo^0x5452454546414445ull);
    if(m_leaf.smooth){
        if((m_frameNumber&255)==0)for(auto p=cache.transitions.begin();p!=cache.transitions.end();){if(p->second.frame+600<m_frameNumber)p=cache.transitions.erase(p);else ++p;}
        if(cache.transitions.size()<16384 || cache.transitions.count(identity)){
            auto& transition=cache.transitions[identity];
            if(transition.ready && transition.frame<=m_frameNumber && transition.frame+60>=m_frameNumber && m_frameClock>=transition.clock){
                const float step=1.f-std::exp(-float(std::clamp(m_frameClock-transition.clock,0.,.1))/.18f);
                if(transition.frame!=m_frameNumber)for(unsigned i=0;i<3;++i)transition.weights[i]+=(weights[i]-transition.weights[i])*step;
                weights=transition.weights;
            }
            transition.weights=weights;transition.ready=true;transition.clock=m_frameClock;transition.frame=m_frameNumber;
        }
    }
    float sum=0;for(float& weight:weights){if(weight<.001f)weight=0;sum+=weight;}
    if(sum<=0)weights={1,0,0};else for(float& weight:weights)weight/=sum;
    const auto layout=detail::DecodeFvf(fvf);
    const auto slot=m_drawSlot;const auto buffer=m_drawStaticBuffer,indexBuffer=m_drawStaticIndexBuffer;const auto serial=m_drawStaticSerial;
    const auto savedIdentity=m_treeDrawIdentity;const auto savedLod=m_treeDrawLod;const bool mayDiscard=m_drawMayDiscard;
    float savedBlend[4];std::memcpy(savedBlend,m_treeBlend,sizeof(savedBlend));
    auto restore=[&]{m_treePreviewDrawing=false;m_drawSlot=slot;m_drawStaticBuffer=buffer;m_drawStaticIndexBuffer=indexBuffer;m_drawStaticSerial=serial;
        m_treeDrawIdentity=savedIdentity;m_treeDrawLod=savedLod;m_drawMayDiscard=mayDiscard;std::memcpy(m_treeBlend,savedBlend,sizeof(savedBlend));};
    m_treePreviewDrawing=true;m_drawSlot=nullptr;m_drawStaticBuffer=m_drawStaticIndexBuffer=VK_NULL_HANDLE;m_drawStaticSerial=0;m_treeDrawIdentity=identity;
    float begin=0;
    try{for(unsigned lod=0;lod<3;++lod){
        const float end=begin+weights[lod];if(weights[lod]<=0)continue;
        auto& level=asset.levels[lod];
        for(size_t j=0;j<level.vertices.size();++j){
            uint32_t colour=0xffffffff;
            if(layout.offset[2]>=0)std::memcpy(&colour,static_cast<const uint8_t*>(vertices)+size_t(level.sourceColour[j])*layout.stride+layout.offset[2],4);
            level.vertices[j].colour=colour;
        }
        m_treeBlend[0]=begin;m_treeBlend[1]=end;m_treeBlend[2]=float(identity&1023u)/1024.f;m_treeBlend[3]=weights[lod]<.9999f?1.f:0.f;m_treeDrawLod=lod;
        if(m_dumpFile)std::fprintf(m_dumpFile,"# tree preview: %016llx LOD %u, %zu triangles; enhanced at %.1f units; blend %.4f interval %.4f..%.4f\n",static_cast<unsigned long long>(geo),lod,level.indices.size()/3,range,weights[lod],begin,end);
        Draw(primitive,d3d::FVF_XYZ|d3d::FVF_NORMAL|d3d::FVF_DIFFUSE|(1u<<8),level.vertices.data(),uint32_t(level.vertices.size()),level.indices.data(),uint32_t(level.indices.size()));
        begin=end;
    }}catch(...){restore();throw;}
    restore();return true;
}

const char* Device::MeshIdName(const MeshIdEntry& e) const
{
    return e.name < m_meshIdNames.size() ? m_meshIdNames.data() + e.name : "";
}

std::pair<const Device::MeshIdEntry*, const Device::MeshIdEntry*> Device::MeshIdsOf(uint64_t geo) const
{
    auto range = std::equal_range(m_meshIds.begin(), m_meshIds.end(), MeshIdEntry{geo},
                                  [](const MeshIdEntry& a, const MeshIdEntry& b) { return a.geo < b.geo; });
    return {m_meshIds.data() + (range.first - m_meshIds.begin()), m_meshIds.data() + (range.second - m_meshIds.begin())};
}

// A new mesh's ids (DrawMeshInfo): a static object's indexed triangles, positioned (XYZ), not skinned.
void Device::HashMeshId(MeshInfo& info, uint32_t fvf, uint32_t stride, const void* vertices, uint32_t vertexCount,
                        const uint16_t* indices, uint32_t indexCount)
{
    const VisualKind kind = VisualKind(m_drawVisualKind);
    if (m_meshIds.empty() || !vertices || !indices || indexCount < 3 || indexCount % 3 ||
        (kind != VisualKind::Static && kind != VisualKind::Room && kind != VisualKind::Unknown))
        return;
    const FvfLayout fl = DecodeFvf(fvf);
    const uint8_t* v = static_cast<const uint8_t*>(vertices);
    info.geo = meshid::Geo(v, stride, vertexCount, fl.offset[4], indices, indexCount);
    info.raw = meshid::Raw(fvf, v, stride, vertexCount, indices, indexCount);
    auto [first, last] = MeshIdsOf(info.geo);
    info.idCandidates = uint32_t(last - first);
    info.rawSame = false;
    info.skyScenery = false;
    for (const MeshIdEntry* e = first; e != last; ++e) {
        if (e->raw == info.raw) info.rawSame = true;
        for (const char* prefix : kSkyScenery)
            if (std::strncmp(MeshIdName(*e), prefix, std::strlen(prefix)) == 0) info.skyScenery = true;
    }
    if (info.skyScenery && m_meshIdStats.loggedSky < 8) {
        ++m_meshIdStats.loggedSky;
        Log("mesh id: '%s' is sky scenery: kept inside the far plane, fogged as the far sky", MeshIdName(*first));
    }
    ++m_meshIdStats.pieces;
    if (first != last) ++m_meshIdStats.known;
    if (info.rawSame) ++m_meshIdStats.rawSame;
    if (m_meshIdStats.loggedPieces < 40) {
        ++m_meshIdStats.loggedPieces;
        if (first == last)
            Log("mesh id: a piece of %u vertices, %u indices (fvf %#x): geo %016llx unknown", vertexCount, indexCount, fvf,
                (unsigned long long)info.geo);
        else
            Log("mesh id: a piece of %u vertices, %u indices: %u:%u '%s' piece %u of %u%s%s", vertexCount, indexCount,
                first->type, first->id, MeshIdName(*first), first->piece, first->pieces,
                last - first > 1 ? " (and other meshes)" : "", info.rawSame ? "" : " (vertex bytes differ: colours added?)");
    }
}

// This draw's piece, for the object (visual) drawing it: the meshes it can be narrowed by each of its pieces.
void Device::NoteMeshPiece()
{
    // (Its results feed the statistics and the log alone: worked out on one frame in 16 - the same objects get named,
    // a little later. Each object's lookup by its visual every frame was ~3% of the render thread over a city.)
    if (m_meshIds.empty() || (m_frameNumber & 15) != 0)
        return;
    // An object (visual) once: its result kept, its draws on later frames skip the work - the candidate lists built,
    // sorted and intersected per piece, every frame, cost the render thread ~2 ms over a city (4500 draws; user
    // 2026-10-14). (The results feed only the statistics and the log.)
    if (m_drawVisual != m_idObject.visual || m_frameNumber != m_idObject.frame) {
        SettleMeshObject();
        m_idObject.visual = m_drawVisual;
        m_idObject.frame = m_frameNumber;
        m_idObject.known = m_drawVisual && m_meshIdObjects.count(m_drawVisual) != 0;
    }
    if (m_idObject.known)
        return;
    const MeshInfo* info = m_drawMesh;
    if (!info || !info->geo || !m_drawVisual)
        return;
    ++m_idObject.pieces;
    auto [first, last] = MeshIdsOf(info->geo);
    std::vector<uint64_t> meshes;
    for (const MeshIdEntry* e = first; e != last; ++e)
        meshes.push_back(uint64_t(e->type) << 32 | e->id);
    std::sort(meshes.begin(), meshes.end());
    meshes.erase(std::unique(meshes.begin(), meshes.end()), meshes.end());
    if (m_idObject.pieces == 1) {
        m_idObject.candidates = std::move(meshes);
    } else {
        std::vector<uint64_t> both;
        std::set_intersection(m_idObject.candidates.begin(), m_idObject.candidates.end(), meshes.begin(), meshes.end(),
                              std::back_inserter(both));
        m_idObject.candidates = std::move(both);
    }
}

// The object whose draws ended: named if one mesh holds all its pieces (its result kept by its visual).
void Device::SettleMeshObject()
{
    if (m_idObject.pieces) {
        auto known = m_meshIdObjects.find(m_idObject.visual);
        const bool first = known == m_meshIdObjects.end();
        const size_t n = m_idObject.candidates.size();
        uint64_t mesh = n == 1 ? m_idObject.candidates.front() : 0;
        if (first) {
            ++m_meshIdStats.objects;
            if (n == 1) ++m_meshIdStats.named;
            else if (n > 1) ++m_meshIdStats.ambiguous;
            if (m_meshIdStats.loggedObjects < 60) {
                ++m_meshIdStats.loggedObjects;
                const char* name = "";
                for (const MeshIdEntry& e : m_meshIds)
                    if (n >= 1 && (uint64_t(e.type) << 32 | e.id) == m_idObject.candidates.front()) { name = MeshIdName(e); break; }
                if (n == 1)
                    Log("mesh id: object %08x = %u:%u '%s' (%u pieces drawn)", m_idObject.visual, uint32_t(mesh >> 32),
                        uint32_t(mesh), name, m_idObject.pieces);
                else if (n > 1)
                    Log("mesh id: object %08x = one of %zu meshes, e.g. %u:%u '%s' (%u pieces drawn)", m_idObject.visual, n,
                        uint32_t(m_idObject.candidates.front() >> 32), uint32_t(m_idObject.candidates.front()), name,
                        m_idObject.pieces);
                else
                    Log("mesh id: object %08x: no mesh holds all its %u pieces", m_idObject.visual, m_idObject.pieces);
            }
        }
        m_meshIdObjects[m_idObject.visual] = {mesh, uint32_t(n), m_frameNumber};
        if (m_meshIdObjects.size() > 50000) m_meshIdObjects.clear();
    }
    m_idObject = MeshIdObject{};
}

void Device::LogMeshIds()
{
    if (m_meshIds.empty())
        return;
    const auto& s = m_meshIdStats;
    Log("mesh ids: %llu static pieces seen, %llu (%.1f%%) known by their geometry (vertex bytes as in rdb.db: %llu); "
        "%llu objects: %llu named, %llu one of several, %llu unknown",
        (unsigned long long)s.pieces, (unsigned long long)s.known, s.pieces ? 100.0 * double(s.known) / double(s.pieces) : 0.0,
        (unsigned long long)s.rawSame, (unsigned long long)s.objects, (unsigned long long)s.named,
        (unsigned long long)s.ambiguous, (unsigned long long)(s.objects - s.named - s.ambiguous));
}

}  // namespace rvk
