#ifdef NDEBUG
#undef NDEBUG
#endif
#include "swapchain_policy.h"
#include "display_color_win32.h"
#include <array>
#include <cassert>
#include <cstdio>

int main(){
    using namespace rvk::presentation;
    std::array<VkSurfaceFormatKHR,5> formats{{
        {VK_FORMAT_B8G8R8A8_UNORM,VK_COLOR_SPACE_HDR10_ST2084_EXT},
        {VK_FORMAT_R16G16B16A16_SFLOAT,VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT},
        {VK_FORMAT_B8G8R8A8_SRGB,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
        {VK_FORMAT_R8G8B8A8_UNORM,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
        {VK_FORMAT_B8G8R8A8_UNORM,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}}};
    // Driver ordering must not let an HDR colour-space alias win over SDR.
    for(unsigned i=0;i<formats.size();++i){
        const auto chosen=SdrSurfaceFormat(formats);assert(chosen);
        assert(chosen->format==VK_FORMAT_B8G8R8A8_UNORM && chosen->colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR);
        std::rotate(formats.begin(),formats.begin()+1,formats.end());
    }
    const VkSurfaceFormatKHR rgba[]={{VK_FORMAT_R8G8B8A8_UNORM,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}};
    assert(SdrSurfaceFormat(rgba)->format==VK_FORMAT_R8G8B8A8_UNORM);
    const VkSurfaceFormatKHR hdrOnly[]={{VK_FORMAT_R16G16B16A16_SFLOAT,VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT}};
    assert(!SdrSurfaceFormat(hdrOnly) && !SdrSurfaceFormat({}));
    const VkSurfaceFormatKHR srgbOnly[]={{VK_FORMAT_B8G8R8A8_SRGB,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}};
    assert(!SdrSurfaceFormat(srgbOnly)); // m_main is already display encoded
    const VkSurfaceFormatKHR legacy[]={{VK_FORMAT_UNDEFINED,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}};
    assert(SdrSurfaceFormat(legacy)->format==VK_FORMAT_B8G8R8A8_UNORM);
    const VkPresentModeKHR modes[]={VK_PRESENT_MODE_FIFO_KHR,VK_PRESENT_MODE_IMMEDIATE_KHR,VK_PRESENT_MODE_MAILBOX_KHR};
    assert(PresentMode(modes,PresentPreference::Auto)==VK_PRESENT_MODE_MAILBOX_KHR);
    assert(PresentMode(modes,ParsePresentPreference("immediate"))==VK_PRESENT_MODE_IMMEDIATE_KHR);
    assert(PresentMode(modes,ParsePresentPreference("fifo"))==VK_PRESENT_MODE_FIFO_KHR);
    assert(PresentMode(modes,ParsePresentPreference("mailbox"))==VK_PRESENT_MODE_MAILBOX_KHR);
    assert(ParsePresentPreference("invalid")==PresentPreference::Invalid);
    const VkPresentModeKHR fifo[]={VK_PRESENT_MODE_FIFO_KHR};
    assert(PresentMode(fifo,PresentPreference::Immediate)==VK_PRESENT_MODE_FIFO_KHR);
    const VkPresentModeKHR immediate[]={VK_PRESENT_MODE_IMMEDIATE_KHR,VK_PRESENT_MODE_FIFO_KHR};
    assert(PresentMode(immediate,PresentPreference::Mailbox)==VK_PRESENT_MODE_IMMEDIATE_KHR);
    const auto desktop=QueryDesktopColor(nullptr);
    std::printf("Desktop read-only query: %ux%u %u Hz; result %ld advanced colour %u/%u SDR white %.1f nits\n",
        desktop.width,desktop.height,desktop.refresh,desktop.queryResult,unsigned(desktop.supported),unsigned(desktop.enabled),double(desktop.sdrWhiteNits));
    std::puts("Swapchain: exact SDR format/colour-space pair, no double sRGB encoding, unchanged automatic present mode and supported diagnostic overrides passed.");
}
