#pragma once
#include "settings_presentation.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace rvk::settings::menu {
// Keep the preset IDs used by the renderer and saved Horizon selections.
inline uint32_t PresetMenuIndex(uint32_t position, uint32_t count) {
    if (count != 7) return position;
    constexpr std::array<uint32_t,7> order={0,1,2,3,5,4,6};
    return position < order.size() ? order[position] : position;
}
inline uint32_t PresetMenuPosition(uint32_t index, uint32_t count) {
    for (uint32_t pos=0;pos<count;++pos) if (PresetMenuIndex(pos,count)==index) return pos;
    return index;
}
inline const char* PresetLabel(const char* name) {
    if (std::strcmp(name,"High Upscaled")==0) return "High (Upscaled)";
    if (std::strcmp(name,"Ultra Upscaled")==0) return "Ultra (Upscaled)";
    return name;
}

inline constexpr const char* categories[]={"General","Display & performance","World & distance","Terrain & rocks","Plants",
    "Lighting & shadows","Sky & sunlight","Water","Weather","Textures & materials","World activity","Colour & effects","Audio","Advanced"};
struct Entry {const char* key;const char* label;const char* section;const char* parent;};
struct Row {size_t index;unsigned depth;};
inline bool is(const char* a,const char* b){return a && std::strcmp(a,b)==0;}
inline bool starts(const char* a,const char* b){return a && std::strncmp(a,b,std::strlen(b))==0;}
inline const char* Parent(const Entry& e){
    if(is(e.key,"RVK_TerrainHD"))return nullptr;
    if(is(e.key,"RVK_BuildingHD")||is(e.key,"RVK_Albedo"))return "RVK_ModernTex";
    return OptionParent(e.key,e.parent);
}
inline int OwnCategory(const Entry& e){
    const auto k=e.key,s=e.section;
    if(is(k,"RVK_RenderBg")||is(k,"RVK_TabPreview")||is(k,"RVK_PerfHud")||is(k,"RVK_PerfCosts")||is(k,"RVK_UiRate")||is(k,"RVK_Aniso")||is(s,"Anti-aliasing"))return 1;
    if(is(k,"RVK_DetailRange")||is(k,"RVK_ViewRange")||is(k,"RVK_FarScenery")||is(k,"RVK_ImmersiveShips"))return 2;
    if(is(s,"Terrain")||SharedGroundLabel(k)||is(k,"RVK_TerraBlend")||is(k,"RVK_EnhancedRocks")||is(k,"RVK_TerrainHD"))return 3;
    if(is(s,"Plants"))return 4;
    if(is(s,"Lighting")&&!is(k,"RVK_TessOn"))return 5;
    if(is(s,"Shadows")||is(k,"RVK_AreaLightOn")||is(k,"RVK_LightGlowOn")||is(k,"RVK_VolOn"))return 5;
    if(is(s,"Sunlight")||is(s,"Day/Night Cycle")||is(s,"Sky")||is(s,"Clouds"))return 6;
    if(is(s,"Water"))return 7;
    if(is(s,"Weather"))return 8;
    if(is(s,"Materials")||is(k,"RVK_TessOn"))return 9;
    if(is(k,"RVK_WorldLife")||starts(k,"RVK_Ambient")||starts(k,"RVK_Live"))return 10;
    if(is(s,"Effects")||is(s,"Colour grading")||is(s,"Vivid Tone")||is(s,"HDR")||is(s,"Depth of field")||is(s,"Particles")||is(s,"Smoke"))return 11;
    if(is(s,"Audio"))return 12;
    if(is(s,"General"))return 0;
    return 13;
}
inline int ParentIndex(const std::vector<Entry>& all,size_t index){
    const char* key=Parent(all[index]);if(!key)return -1;
    for(size_t i=0;i<all.size();++i)if(i!=index && is(all[i].key,key))return int(i);
    return -1;
}
inline int Category(const std::vector<Entry>& all,size_t index,unsigned depth=0){
    const auto& e=all[index];const int parent=ParentIndex(all,index);
    // HDR and the master enhancement switch affect many categories. They do
    // not own those controls' position in the menu.
    if(parent>=0 && depth<8 && !is(all[size_t(parent)].key,"RVK_Hdr") && !is(all[size_t(parent)].key,"RVK_Enhance"))
        return Category(all,size_t(parent),depth+1);
    return OwnCategory(e);
}
inline const char* Title(const Entry& e){
    const char* pairs[][2]={{"RVK_Enhance","Graphics enhancements"},{"RVK_ModernTex","World textures"},
        {"RVK_TerraBlend","Terrain rendering"},{"RVK_EnhancedRocks","Rock detail"},{"RVK_DayCycle","Sunlight"},
        {"RVK_InstantTime","Time preview"},{"RVK_FarScenery","Distant scenery"},{"RVK_DetailRange","Rock and shrub distance"},
        {"RVK_ViewRange","View distance"},{"RVK_ImmersiveShips","Immersive ships"},{"RVK_WindowDepth","Window interiors"},
        {"RVK_WindowActivity","Changing window lights"},{"RVK_BuildWear","Building weathering"},
        {"RVK_RenderScale","Render resolution"},{"RVK_Taa","Anti-aliasing"},{"RVK_TerrainHD","Terrain texture detail"},
        {"RVK_BuildingHD","Building texture detail"},{"RVK_Albedo","HD replacement textures"},{"RVK_Pbr","Material lighting"},
        {"RVK_AutoMat","Character and equipment materials"},{"RVK_AoOn","Ambient occlusion"},
        {"RVK_Hdr","Enhanced lighting"},{"RVK_GradeOn","Colour grading"},{"RVK_WaterOn","Enhanced water"},
        {"RVK_AreaLightOn","Area lighting"},{"RVK_LightGlowOn","Light source glow"},{"RVK_VolOn","Sun shafts"},
        {"RVK_Contact","Contact shadows"},{"RVK_SkyStyle","Sky style"},{"RVK_CloudsOn","Volumetric clouds"},
        {"RVK_WeatherOn","Enhanced weather effects"},{"RVK_WeatherMode","Weather"},{"RVK_Darkness","Night and storm darkness"},
        {"RVK_CrownShade","Tree crown shading"},{"RVK_TessOn","Smoother character shapes"},
        {"RVK_PerfHud","Performance readout"},{"RVK_PerfCosts","Detailed Performance Costs"},
        {"RVK_ZoneClick","Click to continue after zoning"},
        {"RVK_ReworkSound","Reworked sound"}};
    for(const auto& p:pairs)if(is(e.key,p[0]))return p[1];
    return e.label;
}
inline int Rank(const Entry& e){
    const char* first[]={"RVK_Enhance","RVK_RenderScale","RVK_FarScenery","RVK_TerraBlend","RVK_GrassOn","RVK_SunShadow",
        "RVK_DayCycle","RVK_WaterOn","RVK_WeatherMode","RVK_ModernTex","RVK_WorldLife","RVK_Hdr","RVK_ReworkSound"};
    for(const auto* key:first)if(is(e.key,key))return 0;
    return 1;
}
inline std::vector<Row> Rows(const std::vector<Entry>& all,int category,const std::set<std::string>& collapsed={}){
    std::vector<size_t> candidates;for(size_t i=0;i<all.size();++i)if(Category(all,i)==category)candidates.push_back(i);
    const auto sortTitle=[](const Entry& e){
        if(is(e.key,"RVK_TabPreview"))return "Render in Background (preview)";
        if(is(e.key,"RVK_PerfCosts"))return "Performance readout (detailed)";
        return Title(e);
    };
    std::stable_sort(candidates.begin(),candidates.end(),[&](size_t a,size_t b){
        if(Rank(all[a])!=Rank(all[b]))return Rank(all[a])<Rank(all[b]);return std::strcmp(sortTitle(all[a]),sortTitle(all[b]))<0;});
    std::vector<Row> out;std::vector<bool> visited(all.size());
    auto append=[&](auto&& self,size_t i,unsigned depth)->void{
        if(visited[i]||depth>8)return;visited[i]=true;out.push_back({i,depth});
        if(collapsed.count(all[i].key))return;
        for(size_t child:candidates)if(ParentIndex(all,child)==int(i))self(self,child,depth+1);
    };
    for(size_t i:candidates){const int parent=ParentIndex(all,i);
        if(parent<0 || Category(all,size_t(parent))!=category || is(all[size_t(parent)].key,"RVK_Hdr") || is(all[size_t(parent)].key,"RVK_Enhance"))append(append,i,0);}
    // A malformed parent cycle must not make a control disappear.
    for(size_t i:candidates)if(!visited[i]){
        int parent=ParentIndex(all,i);bool hidden=false;
        for(unsigned n=0;parent>=0 && n<9;++n){if(collapsed.count(all[size_t(parent)].key)){hidden=true;break;}parent=ParentIndex(all,size_t(parent));}
        if(!hidden)append(append,i,0);
    }
    return out;
}
}
