#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <vector>
#include <cwchar>

namespace rvk::presentation {
struct DesktopColor {
    LONG queryResult=ERROR_NOT_FOUND;
    uint32_t width=0,height=0,refresh=0,bits=0;
    bool supported=false,enabled=false;
    float sdrWhiteNits=0;
};
// Read-only, once per swapchain creation. No monitor/desktop settings change.
inline DesktopColor QueryDesktopColor(HWND window)
{
    DesktopColor out;
    MONITORINFOEXW monitor{};monitor.cbSize=sizeof(monitor);
    if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTOPRIMARY),&monitor))return out;
    DEVMODEW mode{};mode.dmSize=sizeof(mode);
    if(EnumDisplaySettingsExW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&mode,0)){
        out.width=mode.dmPelsWidth;out.height=mode.dmPelsHeight;out.refresh=mode.dmDisplayFrequency;out.bits=mode.dmBitsPerPel;
    }
    for(unsigned attempt=0;attempt<3;++attempt){
        UINT32 pathCount=0,modeCount=0;
        out.queryResult=GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&pathCount,&modeCount);
        if(out.queryResult!=ERROR_SUCCESS)return out;
        std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
        out.queryResult=QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&pathCount,paths.data(),&modeCount,modes.data(),nullptr);
        if(out.queryResult==ERROR_INSUFFICIENT_BUFFER)continue;
        if(out.queryResult!=ERROR_SUCCESS)return out;
        for(UINT32 i=0;i<pathCount;++i){
            const auto& path=paths[i];
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
            source.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof(source),path.sourceInfo.adapterId,path.sourceInfo.id};
            if(DisplayConfigGetDeviceInfo(&source.header)!=ERROR_SUCCESS || std::wcscmp(source.viewGdiDeviceName,monitor.szDevice))continue;
            DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO color{};
            color.header={DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO,sizeof(color),path.targetInfo.adapterId,path.targetInfo.id};
            out.queryResult=DisplayConfigGetDeviceInfo(&color.header);
            if(out.queryResult==ERROR_SUCCESS){out.supported=color.advancedColorSupported!=0;out.enabled=color.advancedColorEnabled!=0;}
            DISPLAYCONFIG_SDR_WHITE_LEVEL white{};
            white.header={DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL,sizeof(white),path.targetInfo.adapterId,path.targetInfo.id};
            if(DisplayConfigGetDeviceInfo(&white.header)==ERROR_SUCCESS)out.sdrWhiteNits=white.SDRWhiteLevel*.08f;
            return out;
        }
        out.queryResult=ERROR_NOT_FOUND;
        return out;
    }
    return out;
}
}
