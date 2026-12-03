#pragma once
#include <cstdint>

namespace rvk::foliage {
// These UV-preserving leaf/frond repaints blend detail only where the new art
// actually has leaf coverage. The live source supplies the silhouette and any
// unmatched painted regions; transparent atlas padding never turns leaves black.
inline bool PreviewLeafSurface(uint32_t type,uint32_t id) {
    if(type!=1010004u && type!=1010016u && type!=1010017u)return false;
    switch(id) {
    case 31929u: case 21012u: case 20951u: case 21010u:
    case 45049u: case 9867u: case 9658u: case 26305u:
    case 204630u: case 281314u: case 282135u:
        return true;
    default:return false;
    }
}
}
