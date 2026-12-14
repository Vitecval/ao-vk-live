#include "rvk.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
unsigned ringFlushes;

void Log(const char* line)
{
    if (std::strstr(line, "ring buffer full mid-frame")) ++ringFlushes;
    std::fputs(line, stderr);
    std::fputc('\n', stderr);
}

bool CheckBurst(rvk::Device& device, bool betweenFrames, uint32_t color)
{
    constexpr uint32_t side = 1024;
    std::array<rvk::Texture*, 13> textures{};
    std::vector<uint32_t> rgba(size_t(side) * side);
    if (!betweenFrames) device.BeginFrame();
    for (size_t n = 0; n < textures.size(); ++n) {
        std::fill(rgba.begin(), rgba.end(), color + static_cast<uint32_t>(n));
        textures[n] = device.CreateTexture(side, side, rgba.data());
        if (!textures[n]) return false;
    }
    if (betweenFrames) device.BeginFrame();
    if (!device.InFrame()) return false;

    // Record the first draw's arenas while the uploads are still pending.
    const struct Vertex { float x, y, z, rhw; uint32_t color; } triangle[]{
        {0, 0, 0, 1, 0xffffffff}, {16, 0, 0, 1, 0xffffffff}, {0, 16, 0, 1, 0xffffffff}
    };
    device.Clear(rvk::d3d::CLEAR_TARGET | rvk::d3d::CLEAR_ZBUFFER, 0xff000000, 1.f);
    device.DrawPrimitive(rvk::d3d::TriangleList, rvk::d3d::FVF_XYZRHW | rvk::d3d::FVF_DIFFUSE,
                         triangle, 3);
    device.EndFrame();
    device.BeginFrame();
    if (!device.InFrame()) return false;
    // Read one pixel from each source to distinguish pages, offsets and reuse across frame slots.
    auto* strip = device.CreateRenderTarget(static_cast<uint32_t>(textures.size()), 1);
    if (!strip) return false;
    const rvk::Device::Rect src{0, 0, 1, 1};
    for (int n = 0; n < static_cast<int>(textures.size()); ++n) {
        const rvk::Device::Rect dst{n, 0, n + 1, 1};
        device.CopyTexture(strip, &dst, textures[n], &src, false);
    }
    std::array<uint32_t, 13> pixels{};
    if (!device.ReadPixels(strip, pixels.data())) return false;
    for (size_t n = 0; n < pixels.size(); ++n) {
        if (pixels[n] != color + n) {
            std::fprintf(stderr, "Wrong pixel %zu: %08x, expected %08x\n", n, pixels[n],
                         color + static_cast<uint32_t>(n));
            return false;
        }
    }
    device.EndFrame();
    device.DestroyTexture(strip);
    for (auto* texture : textures) device.DestroyTexture(texture);
    return true;
}
}

int main()
{
    rvk::SetLogSink(Log);
    rvk::Device device;
    std::string error;
    if (!device.Init(nullptr, 640, 360, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    if (!CheckBurst(device, false, 0xff3d7e90) || !CheckBurst(device, true, 0xff224040))
        return 2;

    for (int i = 0; i < 4; ++i) {
        device.BeginFrame(true);
        if (!device.InFrame()) return 3;
        device.Clear(rvk::d3d::CLEAR_TARGET | rvk::d3d::CLEAR_ZBUFFER, 0xff12bb34, 1.f);
        device.EndFrame();
    }
    device.BeginFrame();
    if (!device.InFrame()) return 4;
    device.Clear(rvk::d3d::CLEAR_TARGET | rvk::d3d::CLEAR_ZBUFFER, 0xff891a5c, 1.f);
    std::vector<uint32_t> foreground(640 * 360);
    if (!device.ReadPixels(nullptr, foreground.data()) || foreground.back() != 0xff891a5c) return 5;
    device.EndFrame();
    std::printf("Two 52 MiB upload bursts rendered correctly, %u forced ring flushes, foreground restored at 640x360\n",
                ringFlushes);
    return ringFlushes ? 6 : 0;
}
