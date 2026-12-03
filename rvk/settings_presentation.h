#pragma once
#include <cstring>

namespace rvk::settings {
inline bool HiddenOption(const char* key) {
    const char* hidden[]={"RVK_ImprovedTiles","RVK_GroundOn","RVK_GroundOne","RVK_GroundAo","RVK_GroundSun",
        "RVK_SandRipple","RVK_SandPrints","RVK_RippleDepth","RVK_RippleSoft","RVK_DuneLight","RVK_SandGlint",
        "RVK_GroundBlend","RVK_GroundRange","RVK_GroundFar"};
    for(const char* name:hidden)if(std::strcmp(name,key)==0)return true;
    return false;
}
inline const char* SharedGroundLabel(const char* key) {
    const char* pairs[][2]={{"RVK_TerraRough","SharedGround+ Surface roughness"},{"RVK_HDGround","SharedGround+ HD ground textures"},
        {"RVK_CliffJoin","SharedGround+ Cliff edge softness"},{"RVK_GroundRocks","SharedGround+ Rocks and scree"},
        {"RVK_Pebbles","SharedGround+ Pebbles"},{"RVK_GroundGrain","SharedGround+ Surface grain"},
        {"RVK_SnowPowder","SharedGround+ Snow powder"},{"RVK_SnowPrints","SharedGround+ Snow footprints"},
        {"RVK_CliffTex","SharedGround+ Cliff texture projection"},{"RVK_CliffRock","SharedGround+ Cliff rock detail"},
        {"RVK_TileHide","SharedGround+ Reduce tile repetition"},{"RVK_GroundVary","SharedGround+ Terrain colour variation"},
        {"RVK_TerrainFar","SharedGround+ Distant terrain detail"},
        {"RVK_GroundTess","SharedGround+ Snow terrain smoothing"},{"RVK_CliffDepth","SharedGround+ Snow cliff relief"}};
    for(const auto& pair:pairs)if(std::strcmp(pair[0],key)==0)return pair[1];
    return nullptr;
}
inline const char* OptionParent(const char* key,const char* original) {
    if(SharedGroundLabel(key))return std::strcmp(key,"RVK_CliffRock")==0 ? "RVK_CliffTex":"RVK_TerraBlend";
    return original;
}
}
