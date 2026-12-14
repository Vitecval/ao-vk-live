#pragma once
#include "area_haze.h"
#include "area_profiles.h"
#include <algorithm>
#include <cmath>

namespace rvk::copper_sky {
inline float Strength(float mode, float power)
{
    return mode >= 1.5f && std::isfinite(power) ? std::clamp(power, 0.f, 1.f) : 0.f;
}

inline float GradeWeight(float mode, float power, uint32_t zone, bool indoors, bool login)
{
    if (login || !zone) return 0.f;
    const float strength = Strength(mode, power);
    if (indoors) return strength * .38f;
    switch (areas::For(zone)) {
    case areas::Biome::Desert: case areas::Biome::Ash: return strength;
    case areas::Biome::Snow: case areas::Biome::Volcanic: case areas::Biome::Spirit: return strength * .35f;
    default: return strength * .8f;
    }
}

inline void TintHaze(areas::HazeProfile& profile, float amount, float night)
{
    const float tint[] = {1.12f - .20f * night, .97f, .83f + .24f * night};
    for (int i = 0; i < 3; ++i) profile.tint[i] += (tint[i] - profile.tint[i]) * (amount * .58f);
}
}
