#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <string_view>

namespace rvk {

enum class GpuCost : size_t {
    Terrain, TerrainLighting, Grass, Foliage, Scenery, Characters, Sky, Clouds,
    Water, SunShadows, LocalShadows, DepthPrepass, Particles, Weather, ScreenLighting,
    Reflections, PostProcessing, Interface, Other, Count
};

inline constexpr const char* kGpuCostNames[] = {
    "Terrain", "Terrain lighting", "Grass", "Foliage", "Scenery", "Characters", "Sky", "Clouds",
    "Water", "Sun shadows", "Local shadows", "Depth pre-pass", "Particles & effects", "Weather & smoke",
    "Screen lighting", "Reflections", "Post-processing", "Interface", "Other GPU work"
};
static_assert(std::size(kGpuCostNames) == size_t(GpuCost::Count));

inline GpuCost CostOfProfileMark(std::string_view name)
{
    if (name == "scene terrain base") return GpuCost::Terrain;
    if (name == "scene terrain light") return GpuCost::TerrainLighting;
    if (name == "ground grass") return GpuCost::Grass;
    if (name == "scene foliage") return GpuCost::Foliage;
    if (name == "scene statics" || name == "scene rooms") return GpuCost::Scenery;
    if (name == "scene characters") return GpuCost::Characters;
    if (name == "scene sky" || name == "sky cloud cache") return GpuCost::Sky;
    if (name == "clouds") return GpuCost::Clouds;
    if (name == "scene water" || name == "water") return GpuCost::Water;
    if (name == "sun shadows") return GpuCost::SunShadows;
    if (name == "point shadows") return GpuCost::LocalShadows;
    if (name == "depth pre-pass") return GpuCost::DepthPrepass;
    if (name == "particle simulation" || name == "scene effects") return GpuCost::Particles;
    if (name.starts_with("smoke") || name.starts_with("rain") || name.starts_with("sand fog") ||
        name == "storm debris" || name == "snow" || name == "hail") return GpuCost::Weather;
    if (name == "ao" || name == "gi" || name == "volumetric" || name == "contact shadows") return GpuCost::ScreenLighting;
    if (name == "reflections" || name == "environment probe") return GpuCost::Reflections;
    if (name == "bloom" || name == "dof" || name == "tonemap" || name == "taa + sharpen" ||
        name == "depth upsampling" || name == "motion blur" || name == "vivid tone") return GpuCost::PostProcessing;
    if (name == "interface") return GpuCost::Interface;
    return GpuCost::Other;
}

struct DetailedGpuCosts {
    std::array<float, size_t(GpuCost::Count)> ms{};
    bool ready = false;
    bool partialScene = false;

    float& At(GpuCost cost) { return ms[size_t(cost)]; }
    void SeparateClouds(float elapsed) {
        // The cloud command buffer is already included in the depth interval.
        const float time = std::min(elapsed, At(GpuCost::DepthPrepass));
        At(GpuCost::DepthPrepass) -= time;
        At(GpuCost::Clouds) += time;
    }
    void SmoothFrom(const DetailedGpuCosts& sample) {
        if (!ready) { *this = sample; return; }
        for (size_t i = 0; i < ms.size(); ++i) ms[i] += 0.4f * (sample.ms[i] - ms[i]);
        partialScene = sample.partialScene;
    }
    float Total() const {
        float total = 0.0f;
        for (float time : ms) total += time;
        return total;
    }
};

} // namespace rvk
