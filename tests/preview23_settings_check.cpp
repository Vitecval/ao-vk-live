// Runs next to an isolated addon copy. Never bootstraps or launches a game.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "ddraw/rvk_settings.h"
#include "native/ring_ranges.h"
#include "native/view_ranges.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include "../rvk/area_profiles.h"
#include "../rvk/ambient_policy.h"
#include "../rvk/surface_attachment.h"
#include "../rvk/setting_choices.h"
#include "../rvk/options_layout.h"
#include <cstdlib>

int main(int argc,char** argv) {
    for(float frequency:{.20f,.40f,.62f,.75f})for(int i=0;i<20;++i) {
        auto visible=[&](float value){float demand=rvk::ambient::Density(value)*frequency;float n=float(rvk::ambient::Population(demand));return 10.f*n*(demand/n);};
        if(std::fabs((visible((i+1)*.1f)-visible(i*.1f))-1.33f*frequency)>.00001f)return 14;
    }
    {
        using namespace rvk::attachment;
        const auto q=Closest({.5f,.5f,9.f},{0,0,0},{2,0,0},{0,2,0});
        if(std::fabs(q[0]-.5f)>.00001f || std::fabs(q[1]-.5f)>.00001f || q[2]!=0)return 15;
        const auto edge=Closest({4,0,0},{0,0,0},{2,0,0},{0,2,0});if(edge!=Point{2,0,0})return 16;
    }
    // Exercise the actual N3 ring policy: scenery must never expand the small
    // object rings or reach zones that N3 has not loaded. Off is the old policy.
    const float original[5]={.10f,.15f,.30f,.40f,.55f};
    for(float detail:{1.f,2.f,4.f})for(float kept:{.20f,.4f,1.f}) {
        float off[5],on[5],previous=0;
        rnative::rings::ScaledFactors(original,kept,detail,1.f,off);
        rnative::rings::ScaledFactors(original,kept,detail,1.15f,on);
        for(int i=0;i<5;++i) {
            const float wanted=i<2 ? original[i]*detail:std::max(original[i],previous);
            const float old=std::max(original[i],std::min(wanted,kept*2));
            if(std::fabs(off[i]-old)>1e-6f || on[i]<off[i] ||
               on[i]>std::max(original[i],kept*2)+1e-6f ||
               (i<2 && on[i]!=off[i]) || (i>0 && on[i]<on[i-1]))return 9;
            previous=off[i];
        }
    }
    std::puts("scenery rings bounded; small-object budget and disabled policy preserved");
    for(float detail:{1.f,2.f,4.f})for(float kept:{.2f,.75f,1.f})for(float farScale:{1.f,1.5f,2.f,2.5f,3.f}) {
        float base[5],expanded[5];
        rnative::rings::ScaledFactors(original,kept,detail,1.15f,base);
        rnative::rings::ScaledFactors(original,kept,detail,1.15f,expanded,farScale);
        for(int i=0;i<5;++i)
            if(expanded[i]<base[i] || expanded[i]>std::max(original[i],kept*2)+1e-6f ||
               (i>0 && expanded[i]<expanded[i-1]) || (farScale==1 && expanded[i]!=base[i]))return 10;
    }
    float horizon[5];
    rnative::rings::ScaledFactors(original,.75f,2.f,1.15f,horizon,3.f);
    const float expected[5]={.4f,.6f,.9f,1.2f,1.5f};
    for(int i=0;i<5;++i)if(std::fabs(horizon[i]-expected[i])>1e-6f)return 11;
    std::puts("Far Scenery covers distant rock/building zones and stays inside the loaded world");
    float full[5];rnative::rings::ScaledFactors(original,.75f,2.f,1.15f,full,3.f,1.f);
    if(full[0]!=.4f || full[1]!=.6f || full[2]!=1.5f || full[3]!=1.5f || full[4]!=1.5f)return 12;
    const std::vector<float> scales{100,85,75,67,50};
    float scale=100;
    for(float expected:{85.f,75.f,67.f,50.f,50.f}){scale=rvk::settings::StepChoice(scales,scale,1);if(scale!=expected)return 14;}
    for(float expected:{67.f,75.f,85.f,100.f,100.f}){scale=rvk::settings::StepChoice(scales,scale,-1);if(scale!=expected)return 15;}
    HMODULE lib=LoadLibraryA("ao-vk.dll");
    for(float view:{1.f,1.5f,3.f})for(float scenery:{1.f,1.15f,3.f})
        if(rnative::camera::EffectiveRange(view,scenery)!=std::max(view,scenery) ||
           std::fabs(view*rnative::camera::SceneryExtension(view,scenery)-std::max(view,scenery))>1e-6f)return 13;
    if(!lib) {std::printf("load failed %lu\n",GetLastError());return 1;}
    auto set=reinterpret_cast<int(__cdecl*)(const char*,float)>(GetProcAddress(lib,"RvkSettings_Set"));
    auto get=reinterpret_cast<int(__cdecl*)(uint32_t,RvkSettingInfo*)>(GetProcAddress(lib,"RvkSettings_Get"));
    auto count=reinterpret_cast<uint32_t(__cdecl*)()>(GetProcAddress(lib,"RvkSettings_Count"));
    auto preset=reinterpret_cast<int(__cdecl*)(uint32_t)>(GetProcAddress(lib,"RvkPresets_Apply"));
    auto effective=reinterpret_cast<float(__cdecl*)(const char*)>(GetProcAddress(lib,"RvkSettings_Effective"));
    auto current=reinterpret_cast<int(__cdecl*)()>(GetProcAddress(lib,"RvkPresets_Current"));
    if(!set||!get||!count||!preset||!effective)return 2;
    auto check=[](bool ok,const char* why){if(!ok){std::printf("FAILED %s\n",why);std::exit(3);}};
    auto info=[&](const char* name){for(uint32_t i=0;i<count();++i){RvkSettingInfo s{};s.size=sizeof(s);if(get(i,&s)&&std::strcmp(s.name,name)==0)return s;}check(false,name);return RvkSettingInfo{};};
    if(argc==2 && std::strcmp(argv[1],"--cyberpunk-style")==0){
        check(info("RVK_VisualStyle").defaultValue==0 && info("RVK_VisualStyle").type==3,"style is an optional named choice");
        check(std::strcmp(info("RVK_StylePower").parent,"RVK_VisualStyle")==0,"strength grouped beneath visual style");
        set("RVK_Enhance",1);set("RVK_VisualStyle",0);set("RVK_StylePower",1);
        set("RVK_BloomOn",0);set("RVK_GradeOn",0);set("RVK_Contrast",.91f);set("RVK_VividTone",1);
        set("RVK_PtShadows",4);set("RVK_RenderScale",85);set("RVK_WeatherMode",2);
        std::vector<RvkSettingInfo> saved;std::vector<float> values;
        for(uint32_t i=0;i<count();++i){RvkSettingInfo s{};s.size=sizeof(s);get(i,&s);saved.push_back(s);values.push_back(effective(s.name));}
        set("RVK_VisualStyle",1);
        check(effective("RVK_BloomOn")==1 && effective("RVK_GradeOn")==1,"style enables effect parents");
        check(std::fabs(effective("RVK_Contrast")-1.05f)<1e-5f && effective("RVK_VividTone")==0,"coordinated grading avoids doubled adaptive grading");
        for(const auto& s:saved)if(std::strcmp(s.name,"RVK_VisualStyle")!=0)check(info(s.name).value==s.value,"style preserves stored choices");
        std::printf("style quality: point shadows %.2f, render scale %.2f, weather mode %.2f\n",effective("RVK_PtShadows"),effective("RVK_RenderScale"),effective("RVK_WeatherMode"));
        for(const char* key:{"RVK_PtShadows","RVK_RenderScale","RVK_WeatherMode"})
            for(size_t i=0;i<saved.size();++i)if(std::strcmp(saved[i].name,key)==0)
                check(effective(key)==values[i],"quality and weather unchanged");
        set("RVK_Enhance",0);check(effective("RVK_VisualStyle")==0 && effective("RVK_Bloom")==0,"master disables style and effects");set("RVK_Enhance",1);
        set("RVK_VisualStyle",0);
        for(size_t i=0;i<saved.size();++i)check(effective(saved[i].name)==values[i],"switching off restores every effective option");
        set("RVK_VisualStyle",1);set("RVK_StylePower",0);
        for(size_t i=0;i<saved.size();++i)if(std::strcmp(saved[i].name,"RVK_VisualStyle")!=0 && std::strcmp(saved[i].name,"RVK_StylePower")!=0)
            check(effective(saved[i].name)==values[i],"zero strength restores the previous look");
        set("RVK_StylePower",1);preset(3);check(info("RVK_VisualStyle").value==1,"quality preset retains the chosen visual style");
        std::puts("Cyberpunk settings: optional choice, reversible overlay, parent activation, master toggle, strength and quality independence passed");return 0;
    }
    if(argc==2 && std::strcmp(argv[1],"--options-layout")==0){
        using namespace rvk::settings::menu;std::vector<RvkSettingInfo> settings;
        for(uint32_t i=0;i<count();++i){RvkSettingInfo s{};s.size=sizeof(s);check(get(i,&s)!=0,"read visible setting");settings.push_back(s);}
        std::vector<Entry> entries;for(const auto& s:settings)entries.push_back({s.name,s.label,s.section,s.parent});
        std::set<size_t> seen;
        for(size_t c=0;c<std::size(categories);++c){
            const auto rows=Rows(entries,int(c));std::printf("%s: %zu controls\n",categories[c],rows.size());
            for(const auto& row:rows){check(seen.insert(row.index).second,"each menu setting occurs once");check(row.depth<=8,"indentation bounded");
                std::printf("%*s%s [%s]\n",int(row.depth*2),"",Title(entries[row.index]),entries[row.index].key);}
        }
        check(seen.size()==entries.size(),"no visible settings lost behind cross-category parents");
        auto find=[&](const char* key){for(size_t i=0;i<entries.size();++i)if(is(entries[i].key,key))return i;check(false,key);return size_t(0);};
        check(Category(entries,find("RVK_TerraBlend"))==3 && Category(entries,find("RVK_RockGeometry"))==3,"terrain and rocks together");
        check(Category(entries,find("RVK_GrassOn"))==4 && Category(entries,find("RVK_SunShadow"))==5,"plants and shadows organized");
        const auto folded=Rows(entries,3,{"RVK_EnhancedRocks"});
        check(std::none_of(folded.begin(),folded.end(),[&](const auto& row){return is(entries[row.index].key,"RVK_RockGeometry");}),"folding hides only grouped children");
        const auto expanded=Rows(entries,3);check(std::any_of(expanded.begin(),expanded.end(),[&](const auto& row){return is(entries[row.index].key,"RVK_RockGeometry")&&row.depth==1;}),"3D rocks indented beneath rock detail");
        std::puts("PASS menu coverage, categories, default expanded hierarchy and folding");return 0;
    }
    if(argc==2 && std::strcmp(argv[1],"--rock-geometry-defaults")==0){
        check(info("RVK_RockGeometry").defaultValue==1 && info("RVK_RockGeometry").value==1 && info("RVK_RockGeometry").type==0,"3D cliffs and rocks start on");
        check(info("RVK_BarkGeometry").defaultValue==1 && info("RVK_BarkGeometry").value==1 && info("RVK_BarkGeometry").type==0,"3D bark starts on");
        check(std::strcmp(info("RVK_BarkGeometry").parent,"RVK_LeafOn")==0,"3D bark grouped with trees");
        check(std::strcmp(info("RVK_RockGeometry").parent,"RVK_EnhancedRocks")==0,"3D rocks are an Enhanced Rocks suboption");
        for(unsigned quality=0;quality<4;++quality){set("RVK_RockGeometry",1);preset(quality);check(info("RVK_RockGeometry").value==(quality==0?0:1),"enhanced presets enable 3D rocks; Original disables them");}
        set("RVK_RockGeometry",1);set("RVK_Enhance",0);check(effective("RVK_RockGeometry")==0,"original mode disables 3D rocks");
        set("RVK_Enhance",1);check(effective("RVK_RockGeometry")==1,"original mode retains the opt-in preference");set("RVK_RockGeometry",0);
        std::puts("PASS default-on 3D rock toggle, hierarchy, all presets and graphics master");return 0;
    }
    if(argc==2 && std::strcmp(argv[1],"--shared-ground-082")==0){
        set("RVK_Enhance",1);set("RVK_ModernTex",2);set("RVK_GroundOn",0);set("RVK_TerraBlend",2);
        for(float amount:{0.f,.5f,1.f,2.f}){set("RVK_Pebbles",amount);check(std::fabs(effective("RVK_Pebbles")-.15f*amount)<1e-6f,"SharedGround+ pebble control reaches effective rendering settings");check(std::fabs(info("RVK_Pebbles").value-amount)<1e-6f,"pebble preference remains unscaled in storage/UI");}
        set("RVK_TerraBlend",1);check(effective("RVK_Pebbles")==0,"Shared Ground does not inherit SharedGround+ decorations");
        set("RVK_TerraBlend",2);set("RVK_Enhance",0);check(effective("RVK_Pebbles")==0,"Original graphics disable SharedGround+ pebbles");
        set("RVK_Enhance",1);set("RVK_GroundOn",1);check(effective("RVK_Pebbles")==2,"legacy Enhanced Ground density remains unchanged");
        std::puts("SharedGround+ pebble settings: off, fractional, standard, doubled; mode transitions and saved values passed");return 0;
    }
    if(argc==4 && std::strcmp(argv[1],"--check-material-defaults")==0) {
        const float terrain=float(std::atof(argv[2])),building=float(std::atof(argv[3]));
        check(info("RVK_TerrainHD").defaultValue==1 && info("RVK_BuildingHD").defaultValue==1,"fresh material loader defaults enabled");
        auto retained=[&](){check(std::fabs(info("RVK_TerrainHD").value-terrain)<.001f && std::fabs(info("RVK_BuildingHD").value-building)<.001f,"missing defaults initialize; explicit personal material choices retained");};
        retained();
        for(unsigned i=0;i<4;++i){check(preset(i)!=0,"apply quality preset");retained();}
        set("RVK_Enhance",0);check(effective("RVK_TerrainHD")==0&&effective("RVK_BuildingHD")==0,"Original graphics still disables effective materials");
        set("RVK_Enhance",1);retained();
        check(std::fabs(effective("RVK_TerrainHD")-terrain)<.001f&&std::fabs(effective("RVK_BuildingHD")-building)<.001f,"restoring enhancements restores material choices");
        std::puts("PASS material defaults, missing-key initialization, personal choices, presets and Original mode");return 0;
    }
    if(argc>1&&(std::strcmp(argv[1],"--save-sound")==0||std::strcmp(argv[1],"--check-sound")==0)) {
        auto s=info("RVK_ReworkSound");check(s.type==0&&s.defaultValue==0&&s.min==0&&s.max==1&&!s.parent&&std::strcmp(s.label,"Reworked Sound")==0,"default-off independent audio toggle");
        auto volume=info("RVK_SoundVol");check(volume.type==2&&std::abs(volume.defaultValue-.6f)<.001f&&volume.min==0&&volume.max==1&&!volume.parent,"independent ambience volume metadata");
        if(std::strcmp(argv[1],"--check-sound")==0){check(s.value==1,"sound choice persisted across process restart");check(std::abs(volume.value-.25f)<.001f,"ambience volume persisted across process restart");set(s.name,0);std::puts("PASS sound persistence/off and volume");return 0;}
        check(s.value==0,"fresh sound choice starts off");set(s.name,1);set("RVK_Enhance",0);check(effective(s.name)==1,"audio independent of graphics master");
        for(unsigned i=0;i<4;++i){set(s.name,1);check(preset(i)!=0&&info(s.name).value==0,"all built-in presets leave sound off");}
        set(s.name,1);set(volume.name,.25f);check(std::abs(effective(volume.name)-.25f)<.001f,"ambience volume independent of graphics master");std::puts("PASS sound metadata/defaults/presets; saved explicit On and volume without opening audio device");return 0;
    }
    if(argc>2 && (std::strcmp(argv[1],"--save-tooltips")==0 || std::strcmp(argv[1],"--check-tooltips")==0)) {
        const float wanted=float(std::atoi(argv[2]));check(wanted==0 || wanted==1,"tooltip argument");
        if(std::strcmp(argv[1],"--save-tooltips")==0)set("RVK_InstantTips",wanted);
        const auto s=info("RVK_InstantTips");
        check(s.type==0 && s.defaultValue==0 && !s.parent && std::strcmp(s.section,"General")==0,"default-off independent General checkbox");
        check(std::strcmp(s.label,"Instant tooltips")==0 && s.help && std::strcmp(s.help,"Show item and interface tooltips without the usual hover delay.")==0,"exact tooltip label/help");
        check(s.value==wanted && effective(s.name)==wanted,"tooltip choice survives process restart");
        std::puts("PASS: Instant tooltips metadata, default and persisted value");return 0;
    }
    if(argc>2 && std::strcmp(argv[1],"--tooltip-live")==0) {
        HMODULE gui=LoadLibraryExA(argv[2],nullptr,DONT_RESOLVE_DLL_REFERENCES);check(gui!=nullptr,"load non-executed GUI image");
        auto* operand=reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(gui)+0x157C7C);
        check(*operand==500,"original tooltip delay");set("RVK_InstantTips",0);
        for(int i=0;i<10;++i){set("RVK_InstantTips",1);check(*operand==0,"settings API applies immediately without a render-device restart");set("RVK_InstantTips",0);check(*operand==500,"settings API restores immediately");}
        FreeLibrary(gui);std::puts("PASS: persisted settings API applies zero/500 delay immediately in ten cycles");return 0;
    }
    if(argc>2 && (std::strcmp(argv[1],"--save-perma")==0 || std::strcmp(argv[1],"--check-perma")==0)) {
        const int mode=std::atoi(argv[2]);check(mode==3 || mode==4,"permanent mode argument");
        if(std::strcmp(argv[1],"--save-perma")==0) {
            set("RVK_Enhance",1);set("RVK_TimeOfDay",14);set("RVK_TimeSpeed",20);set("RVK_DayCycle",float(mode));
        }
        check(info("RVK_DayCycle").max==4 && std::strcmp(info("RVK_DayCycle").choices,"0 2")==0,"Sunlight choices retain legacy storage range");
        check(info("RVK_DayCycle").value==mode && effective("RVK_TimeOfDay")== (mode==3 ? 13.5f:0.f) && effective("RVK_TimeSpeed")==0,"permanent clock survives process restart");
        set("RVK_DayCycle",0);
        check(effective("RVK_TimeOfDay")==14 && effective("RVK_TimeSpeed")==20,"permanent mode preserves manual clock preferences");
        set("RVK_DayCycle",float(mode));
        std::puts("permanent day/night mode persisted and holds the effective clock");return 0;
    }
    if(argc>2 && std::strcmp(argv[1],"--check-density")==0) {
        check(std::fabs(info("RVK_AmbientMotes").value-std::atof(argv[2]))<.0001,"density migrates once and survives restart");
        std::puts("density migration passed");return 0;
    }
    if(argc>2 && std::strcmp(argv[1],"--check-brightness")==0) {
        check(std::fabs(info("RVK_AmbientBright").value-std::atof(argv[2]))<.0001,"brightness migrates once and survives restart");
        std::puts("brightness migration passed");return 0;
    }
    if(argc>1)check(info("RVK_EnhancedRocks").value==.4f,"rock strength survives restart");
    if(argc>1)check(info("RVK_CharacterStyle").value==1,"Reworked artwork survives restart");
    if(argc>1)check(effective("RVK_RockShape")==0,"legacy rock shape stays disabled after restart");
    if(argc>1)check(info("RVK_ZoneScreen").value==0,"zoning toggle survives restart");
    if(argc>1)check(info("RVK_ZoneClick").value==1,"click-to-continue survives restart");
    if(argc>1)check(std::fabs(info("RVK_TerraRough").value-.35f)<.001,"restart terrain roughness");
    if(argc>1){check(std::fabs(info("RVK_ICCGlossiness").value-.2f)<.001,"restart gloss");check(info("RVK_ICCArtwork").value==1,"restart artwork");check(effective("RVK_TimeOfDay")==14 && effective("RVK_TimeSpeed")==1,"restart manual clock");check(effective("RVK_FarScenery")==1 && effective("RVK_SceneryDist")==3 && effective("RVK_ViewRange")==3,"restart far scenery");check(info("RVK_ViewRange").value==1.5f,"restart stored ordinary view range");std::puts("saved selections, Far Scenery and manual time survived process restart");return 0;}
    check(info("RVK_TerraRough").defaultValue==.6f && info("RVK_TerraRough").min==0 &&
          info("RVK_TerraRough").max==1 && info("RVK_TerraRough").step==.05f,"terrain roughness schema");
    for(int i=0;i<=20;++i){set("RVK_TerraRough",i*.05f);check(std::fabs(info("RVK_TerraRough").value-i*.05f)<.001,"terrain roughness steps");}
    set("RVK_TerraRough",.35f);
    check(info("RVK_AutoMat").type==0 && info("RVK_CharacterStyle").defaultValue==0 &&
          info("RVK_CharacterStyle").min==0 && info("RVK_CharacterStyle").max==1 &&
          std::strcmp(info("RVK_CharacterStyle").parent,"RVK_AutoMat")==0,"backward-compatible character artwork selector");
    set("RVK_CharacterStyle",1);
    check(info("RVK_EnhancedRocks").defaultValue==1 && info("RVK_EnhancedRocks").min==0 && info("RVK_EnhancedRocks").max==1,"rock strength schema");
    check(info("RVK_RockGeometry").defaultValue==1 && info("RVK_RockGeometry").value==1 && info("RVK_RockGeometry").type==0,"3D cliffs and rocks start on");
    check(std::strcmp(info("RVK_RockGeometry").parent,"RVK_EnhancedRocks")==0,"3D rocks are an Enhanced Rocks suboption");
    set("RVK_RockShape",.3f);
    check(effective("RVK_RockShape")==0,"legacy rock shape cannot enable geometry");
    for(uint32_t i=0;i<count();++i){RvkSettingInfo item{};item.size=sizeof(item);get(i,&item);check(std::strcmp(item.name,"RVK_RockShape")!=0,"discontinued shape control hidden");}
    set("RVK_Enhance",1);set("RVK_EnhancedRocks",.4f);
    check(effective("RVK_EnhancedRocks")==.4f,"rock strength effective");
    set("RVK_Enhance",0);check(effective("RVK_EnhancedRocks")==0,"original mode disables rock enhancement");
    check(effective("RVK_RockShape")==0,"original mode disables rock geometry");
    set("RVK_Enhance",1);check(effective("RVK_EnhancedRocks")==.4f,"original mode preserves rock preference");
    check(info("RVK_FarScenery").defaultValue==0,"far scenery opt-in default");
    check(info("RVK_RenderBg").defaultValue==0,"background rendering remains off by default");
    check(info("RVK_ZoneClick").defaultValue==0 && info("RVK_ZoneClick").value==0,"continue gate starts off on a fresh installation");
    check(info("RVK_SceneryDist").min==1 && info("RVK_SceneryDist").max==3 &&
          std::strcmp(info("RVK_SceneryDist").parent,"RVK_FarScenery")==0,"far distance schema");
    set("RVK_Enhance",1);set("RVK_ViewRange",1.5f);set("RVK_FarScenery",1);
    for(int i=0;i<=8;++i){const float v=1+i*.25f;set("RVK_SceneryDist",v);check(effective("RVK_SceneryDist")==v,"far distance steps");}
    check(effective("RVK_ViewRange")==3 && info("RVK_ViewRange").value==1.5f,"far scenery effective camera/fog range");
    set("RVK_FarScenery",0);
    check(effective("RVK_SceneryDist")==1 && effective("RVK_ViewRange")==1.5f,"far scenery off restores ordinary reach");
    set("RVK_FarScenery",1);set("RVK_Enhance",0);
    check(effective("RVK_FarScenery")==0 && effective("RVK_ViewRange")==1,"original mode disables far scenery");
    set("RVK_Enhance",1);
    check(effective("RVK_FarScenery")==1,"restore far scenery preference");
    const char* cosmetics[]={"RVK_LivePeople","RVK_NPCVariety","RVK_ArmoredCivilians","RVK_LiveDrones","RVK_AirTraffic","RVK_PhasefrontTraffic","RVK_OrbitalCraft","RVK_LiveWild","RVK_LiveMachine","RVK_LiveAtmos"};
    for(const char* name:cosmetics)check(set(name,1)==0,"Living control should be absent");
    for(uint32_t i=0;i<count();++i){RvkSettingInfo s{};s.size=sizeof(s);if(get(i,&s))check(std::strcmp(s.section,"Living Rubi-Ka")!=0,"Living section should be absent");}
    for(uint32_t i=0;i<count();++i){RvkSettingInfo s{};s.size=sizeof(s);if(get(i,&s)){check(std::strcmp(s.name,"RVK_ImprovedTiles")!=0&&std::strcmp(s.name,"RVK_GroundOn")!=0&&std::strcmp(s.name,"RVK_GroundAo")!=0,"obsolete controls stay hidden");if(std::strcmp(s.name,"RVK_Pebbles")==0)check(std::strcmp(s.parent,"RVK_TerraBlend")==0&&std::strncmp(s.label,"SharedGround+ ",13)==0,"SG+ pebbles grouped and named");}}
    check(std::strcmp(info("RVK_DayCycle").label,"Sunlight")==0&&std::strcmp(info("RVK_DayCycle").choices,"0 2")==0,"Sunlight labels and choices");
    check(info("RVK_ICCArtwork").defaultValue==0,"default artwork");
    const auto gloss=info("RVK_ICCGlossiness");
    check(gloss.min==0 && gloss.max==1 && std::fabs(gloss.step-.1f)<.0001 && gloss.defaultValue==.5f,"slider schema");
    for(int v=0;v<=10;++v){set("RVK_ICCGlossiness",v/10.f);check(std::fabs(info("RVK_ICCGlossiness").value-v/10.f)<.0001,"slider values");}
    set("RVK_ICCArtwork",1);set("RVK_ICCGlossiness",.2f);
    set("RVK_FarScenery",0);set("RVK_SceneryDist",1.5f);
    check(info("RVK_SkipHugeShadows").defaultValue==0 && std::strcmp(info("RVK_SkipHugeShadows").parent,"RVK_SunShadow")==0,"huge-shadow toggle defaults off under Sun shadows");
    check(info("RVK_ZoneScreen").defaultValue==1,"zoning enabled by default");
    set("RVK_ZoneClick",1);
    check(info("RVK_VividTone").defaultValue==0,"Vivid Tone defaults off");
    set("RVK_VividTone",1);
    for(unsigned p=0;p<4;++p){check(info("RVK_CharacterStyle").value==1,"presets preserve character artwork");set("RVK_ZoneScreen",0);set("RVK_SkipHugeShadows",1);preset(p);check(info("RVK_SkipHugeShadows").value==0,"every preset defaults huge-shadow skipping off");check(info("RVK_ZoneScreen").value==1,"every preset enables zoning");check(info("RVK_ZoneClick").value==1,"presets preserve the optional continue preference");if(p<3)check(info("RVK_ICCArtwork").value==1 && std::fabs(info("RVK_ICCGlossiness").value-.2f)<.001,"independent ICC preferences");for(const char* name:cosmetics)check(set(name,1)==0,"preset restored Living controls");check(info("RVK_CloudsOn").value==0,"preset clouds default off");}
    check(info("RVK_ICCArtwork").value==0 && info("RVK_ICCGlossiness").value==.7f && effective("RVK_ImprovedTiles")==0,"Ultra artwork/gloss/tiles off");
    check(info("RVK_VividTone").value==1,"presets preserve optional Vivid Tone");
    check(current && current()==3,"Ultra reports Ultra before customization");
    set("RVK_ICCGlossiness",.6f);check(current()==-1,"customizing Ultra reports Custom");set("RVK_ICCGlossiness",.7f);
    check(info("RVK_ModernTex").value==2 && info("RVK_Albedo").value==1,"Ultra HD on");
    check(info("RVK_HDGround").value==1 && effective("RVK_HDGround")==1,"Ultra HD Ground enabled");
    check(info("RVK_AmbientBright").value==1.5f && info("RVK_AmbientBright").defaultValue==1.5f && rvk::ambient::Brightness(1)==1.5f,"Ultra brightness default 1.5 with the existing scale");
    check(info("RVK_DayCycle").value==2 && effective("RVK_TimeOfDay")==-1 && effective("RVK_TimeSpeed")==1,"Ultra server daylight");
    check(info("RVK_BuildWear").value==1 && info("RVK_GlobalShiny").value==.5f,"Ultra material defaults");
    check(info("RVK_FarScenery").value==1 && info("RVK_SceneryDist").value==3,"Ultra enables extended range at 3x");
    check(std::fabs(info("RVK_TerraRough").value-.6f)<.001,"Ultra surface roughness 0.6");
    check(effective("RVK_LightGlow")>.5f && effective("RVK_AmbientMotes")>0 && info("RVK_AmbientMode").value==1 &&
          effective("RVK_AreaLight")>.5f && info("RVK_SkyStyle").value==1,"Ultra enables requested sky/glow/automatic/area defaults");
    check(effective("RVK_ShipLights")==1 && effective("RVK_ShipLightPower")>.5f,"Ultra ship beacons and nearby illumination");
    check(std::fabs(info("RVK_AmbientMotes").value-1.5f)<.0001f && std::fabs(info("RVK_AmbientMotes").defaultValue-1.5f)<.0001f,"ambient density default 1.5");
    check(info("RVK_SkyClouds").value==1 && info("RVK_SkyTraffic").value==1 && info("RVK_CloudsOn").value==0,"Ultra sky enhancements independent of legacy clouds");
    check(info("RVK_WaterStyle").value==1.f,"Ultra uses Water Style Look 1");
    check(info("RVK_HazeMode").value==1 && info("RVK_HazeMode").defaultValue==1 &&
          info("RVK_HazeMode").type==3 && std::strcmp(info("RVK_HazeMode").choices,"1 0")==0 &&
          effective("RVK_FarHaze")>.5f,"Ultra uses adjustable playfield-aware haze");
    set("RVK_AmbientOn",0);set("RVK_LightGlowOn",0);
    set("RVK_LightGlowOn",1);set("RVK_LightGlow",.6f);
    check(std::fabs(effective("RVK_LightGlow")-.6f)<.001,"light source halo independent strength");
    set("RVK_LightGlowOn",0);
    set("RVK_AmbientOn",1);set("RVK_AmbientMotes",1.2f);
    check(std::fabs(effective("RVK_AmbientMotes")-1.2f)<.001,"ambient life density independent of combat effects");
    set("RVK_AmbientOn",0);
    check(info("RVK_AmbientMode").max==8 && info("RVK_AmbientMode").value==0,"named ambient modes and explicit off");
    set("RVK_AmbientMode",1);check(info("RVK_AmbientMode").value==1 && effective("RVK_AmbientMotes")>0 && effective("RVK_AmbientStyle")==0,"automatic mode enables biome selection");
    set("RVK_AmbientMode",4);check(info("RVK_AmbientMode").value==4 && effective("RVK_AmbientStyle")==3,"spores mode retains existing style mapping");
    set("RVK_AmbientMode",0);check(effective("RVK_AmbientMotes")==0 && effective("RVK_AmbientBright")==0,"named off really disables particles");
    check(rvk::areas::Ambient(386)==3 && rvk::areas::Ambient(4605)==6 && rvk::areas::Ambient(4320)==5 && rvk::areas::Ambient(4880)==4,"automatic cavern Inferno Penumbra and Scheol profiles");
    check(rvk::areas::Ambient(4692)==8 && rvk::areas::Ambient(4540)==8,"SL gardens and forests use pollen/fireflies instead of embers");
    set("RVK_AreaLightOn",1);check(effective("RVK_AreaLight")>.5f,"area lighting optional strength");set("RVK_AreaLightOn",0);
    set("RVK_SkyStyle",1);check(effective("RVK_Stars")==1 && effective("RVK_StarBright")==1.45f && effective("RVK_Galaxy")==.5f,"starry sky style selects bounded procedural stars");set("RVK_SkyStyle",0);
    set("RVK_FullScenery",1);check(effective("RVK_FarDetail")==1 && effective("RVK_SceneryFill")>.5f,"fuller scenery and distant shading control");set("RVK_FarScenery",0);check(effective("RVK_FarDetail")==0,"distant shading disabled with far scenery");set("RVK_FarScenery",1);set("RVK_FullScenery",0);
    set("RVK_InstantTime",1);
    check(effective("RVK_TimeOfDay")==13.5f && effective("RVK_TimeSpeed")==1 && info("RVK_InstantTime").value==1,"instant day 13.5");
    set("RVK_InstantTime",2);
    check(effective("RVK_TimeOfDay")==0 && info("RVK_InstantTime").value==2,"instant night zero");
    set("RVK_TimeOfDay",14);set("RVK_TimeSpeed",20);
    check(info("RVK_InstantTime").value==0 && effective("RVK_TimeOfDay")==14,"custom clock independent of shortcut");
    set("RVK_InstantTime",0);
    set("RVK_Pebbles",1);check(effective("RVK_Pebbles")==.15f,"Shared Ground+ sparse pebble density");
    check(info("RVK_ZoneClick").defaultValue==0 && std::strcmp(info("RVK_ZoneClick").parent,"RVK_ZoneScreen")==0,"click-to-continue is optional and off by default");
    set("RVK_ZoneClick",1);
    set("RVK_ZoneScreen",0);check(info("RVK_ZoneScreen").value==0 && effective("RVK_ZoneClick")==0,"disabled zoning also disables the continue gate");
    check(effective("RVK_TimeOfDay")==-1 && effective("RVK_TimeSpeed")==1,"instant shortcut restores server/cycle clock");
    set("RVK_InstantTime",1);set("RVK_TimeOfDay",14);set("RVK_InstantTime",1);
    check(effective("RVK_TimeOfDay")==13.5f,"reselect day after manual console hour");
    set("RVK_InstantTime",0);
    set("RVK_TimeOfDay",14);set("RVK_TimeSpeed",20);
    check(effective("RVK_TimeOfDay")==14 && effective("RVK_TimeSpeed")==20,"manual clock must override Enhanced Daylights");
    check(info("RVK_DayCycle").value==2 && effective("RVK_Hdr")==1 && effective("RVK_PixelLight")==1,"manual clock must retain daylight lighting");
    set("RVK_TimeSpeed",1);set("RVK_TimeOfDay",14);
    set("RVK_DayCycle",3);
    check(effective("RVK_TimeOfDay")==13.5f && effective("RVK_TimeSpeed")==0,"PermaDay freezes noon");
    set("RVK_DayCycle",4);
    check(effective("RVK_TimeOfDay")==0 && effective("RVK_TimeSpeed")==0,"PermaNight freezes midnight");
    set("RVK_Enhance",0);check(effective("RVK_DayCycle")==0 && effective("RVK_TimeOfDay")==14 && effective("RVK_TimeSpeed")==1,"enhancements off suspends the permanent cycle");
    set("RVK_Enhance",1);check(effective("RVK_TimeOfDay")==0 && effective("RVK_TimeSpeed")==0,"enhancements on restores PermaNight");
    set("RVK_InstantTime",1);check(info("RVK_DayCycle").value==0 && effective("RVK_TimeOfDay")==13.5f && effective("RVK_TimeSpeed")==1,"instant shortcut releases the permanent clock");
    set("RVK_TimeOfDay",14);
    set("RVK_DayCycle",0);set("RVK_DayCycle",2);
    check(effective("RVK_TimeOfDay")==14,"lighting selection must retain manual hour");
    set("RVK_TimeOfDay",-1);
    check(effective("RVK_TimeOfDay")==-1 && effective("RVK_TimeSpeed")==1,"manual reset must restore automatic clock");
    set("RVK_TimeOfDay",14);
    for(int v=0;v<=20;++v){set("RVK_GlobalShiny",v/20.f);check(std::fabs(info("RVK_GlobalShiny").value-v/20.f)<.0001,"global shiny slider");}
    set("RVK_ICCArtwork",1);set("RVK_ICCGlossiness",.2f);
    set("RVK_TerraRough",.35f);
    set("RVK_EnhancedRocks",.4f);
    set("RVK_RockShape",.3f);
    std::puts("settings passed: Ultra defaults, server clock default, manual override/reset/restart, gloss sliders, Enhanced Rocks and no Living controls");
}
