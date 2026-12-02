#pragma once
#include <vulkan/vulkan.h>
#include <algorithm>
#include <optional>
#include <span>
#include <string_view>

namespace rvk::presentation {
// m_main already contains tone-mapped, display-encoded SDR values. A blit to
// an SRGB image would encode them a second time; a PQ/linear HDR colour space
// would interpret those bytes incorrectly. Match both parts of the pair.
inline std::optional<VkSurfaceFormatKHR> SdrSurfaceFormat(std::span<const VkSurfaceFormatKHR> formats)
{
    for(auto format:{VK_FORMAT_B8G8R8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM})
        for(const auto& candidate:formats)
            if(candidate.format==format && candidate.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)return candidate;
    // Legacy WSI implementations used one UNDEFINED entry to allow any format.
    if(formats.size()==1 && formats[0].format==VK_FORMAT_UNDEFINED &&
       formats[0].colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        return VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    return std::nullopt;
}

enum class PresentPreference { Auto, Immediate, Mailbox, Fifo, Invalid };
inline PresentPreference ParsePresentPreference(std::string_view name)
{
    if(name.empty() || name=="auto")return PresentPreference::Auto;
    if(name=="immediate")return PresentPreference::Immediate;
    if(name=="mailbox")return PresentPreference::Mailbox;
    if(name=="fifo")return PresentPreference::Fifo;
    return PresentPreference::Invalid;
}
inline VkPresentModeKHR PresentMode(std::span<const VkPresentModeKHR> modes,PresentPreference preference)
{
    const auto has=[&](VkPresentModeKHR mode){return std::find(modes.begin(),modes.end(),mode)!=modes.end();};
    if(preference==PresentPreference::Immediate && has(VK_PRESENT_MODE_IMMEDIATE_KHR))return VK_PRESENT_MODE_IMMEDIATE_KHR;
    if(preference==PresentPreference::Mailbox && has(VK_PRESENT_MODE_MAILBOX_KHR))return VK_PRESENT_MODE_MAILBOX_KHR;
    if(preference==PresentPreference::Fifo && has(VK_PRESENT_MODE_FIFO_KHR))return VK_PRESENT_MODE_FIFO_KHR;
    // Preserve the existing default until retail comparison isolates the delay.
    if(has(VK_PRESENT_MODE_MAILBOX_KHR))return VK_PRESENT_MODE_MAILBOX_KHR;
    if(has(VK_PRESENT_MODE_IMMEDIATE_KHR))return VK_PRESENT_MODE_IMMEDIATE_KHR;
    return VK_PRESENT_MODE_FIFO_KHR; // guaranteed by VK_KHR_surface
}
}
