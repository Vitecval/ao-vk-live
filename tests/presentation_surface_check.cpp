// Exercise real Win32 WSI without launching AO or changing desktop settings.
#include "rvk.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
PFN_vkQueuePresentKHR realPresent=nullptr;
unsigned accepted=0;
VKAPI_ATTR VkResult VKAPI_CALL ObservePresent(VkQueue queue,const VkPresentInfoKHR* info){
    const auto result=realPresent(queue,info);
    if(result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR)++accepted;
    return result;
}
}

int main(int argc,char** argv){
    const char* mode=argc>1?argv[1]:"auto";
    const bool borderless=argc>2 && std::strcmp(argv[2],"borderless")==0;
    SetEnvironmentVariableA("RANDYVK_PRESENT_MODE",mode);
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=L"AoVkPresentationSurfaceCheck";
    if(!RegisterClassW(&wc))return 1;
    const DWORD style=borderless?WS_POPUP:WS_OVERLAPPEDWINDOW;
    const DWORD ex=WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW;
    RECT rect{0,0,640,360};AdjustWindowRectEx(&rect,style,FALSE,ex);
    HWND window=CreateWindowExW(ex,wc.lpszClassName,L"AO-VK local presentation check",style,100,100,
        rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,nullptr);
    if(!window)return 2;
    ShowWindow(window,SW_SHOWNOACTIVATE);
    bool okay=false;
    {
        rvk::Device device;std::string error;
        if(!device.Init(window,640,360,&error)){std::printf("Init failed: %s\n",error.c_str());DestroyWindow(window);return 3;}
        realPresent=rvk::vk::vkQueuePresentKHR;rvk::vk::vkQueuePresentKHR=ObservePresent;
        device.ProfileWindow(true,"surface check");
        for(unsigned frame=0;frame<120;++frame){
            MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
            if(frame==60)device.RefreshPresentation(); // same size, as a display-mode notification would request
            device.BeginFrame();device.Clear(3,0xff304050,1);device.EndFrame();
        }
        device.ProfileWindow(false,"surface check");
        std::vector<uint32_t> pixels(640*360);
        const bool read=device.ReadPixels(nullptr,pixels.data());
        okay=read && (pixels[180*640+320]&0xffffff)==0x304050 && accepted>=100;
        rvk::vk::vkQueuePresentKHR=realPresent;
    }
    DestroyWindow(window);UnregisterClassW(wc.lpszClassName,wc.hInstance);
    std::printf("SURFACE %s: mode %s, %s, %u accepted presents; SDR readback %s; same-size refresh exercised\n",
        okay?"PASS":"FAIL",mode,borderless?"borderless":"windowed",accepted,okay?"matched":"failed");
    return okay?0:4;
}
