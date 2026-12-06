#pragma once
#include <cstdint>
namespace rvk::icc {
constexpr uint32_t Playfield = 655;
inline bool Paving(uint32_t type,uint32_t id) {
    if(type==1010021 || type==1010022)type=1010006;
    return type==1010006 && (id==21 || id==22);
}
inline bool Target(uint32_t type,uint32_t id) {
    // Only aliases explicitly belonging to the same resource identity.
    if (type==1010016 || type==1010017) type=1010004;
    if (type==1010021 || type==1010022) type=1010006;
    return (type==1010004 && id==295610) || Paving(type,id);
}
inline bool EnhancedOriginalMaterial(unsigned modern,unsigned artwork,bool inIcc,uint32_t type,uint32_t id) {
    // Both AnarchyHD artwork modes share the exact Enhanced Original paving
    // material set. The separate facade choice remains scoped to ICC.
    return modern==2 && (Paving(type,id) || (inIcc && artwork==1 && Target(type,id)));
}
}
