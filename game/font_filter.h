#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace utdc::type {
// The pause menu and HUD can share a TCW and sampler but need different
// coverage. Reserve the bit after the sampler state in the Vulkan cache.
inline constexpr std::uint64_t cache_flag(std::uint32_t tsp) {
    return (tsp == 0x949024edu || tsp == 0x949024f6u) ? 1ull << 18 : 0;
}

// Retain the greys of the original lettering. A broad coverage ramp
// lets the background show through at the edge of a stroke.
inline std::uint32_t menu_pixel(float value) {
    const auto ramp = [value](float low, float high) {
        const float t = std::clamp((value-low)/(high-low), 0.f, 1.f);
        return t*t*(3-2*t);
    };
    const float v = .28f*value + .72f*255*ramp(92,172);
    const float coverage = .38f*ramp(10,80) + .62f*ramp(0,125);
    const auto light = static_cast<unsigned>(v+.5f);
    const auto alpha = static_cast<unsigned>(coverage*255+.5f);
    return (alpha<<24) | light*0x010101u;
}

// One pass per texture cache miss. Match the decoded menus, never a VRAM
// address: the game reuses that storage for other art when changing levels.
inline unsigned refine(std::vector<std::uint32_t>& rgba, std::uint32_t tsp) {
    const bool small = tsp == 0x949024edu;
    if (!cache_flag(tsp)) return 1;
    const int dim = small ? 256 : 512;
    if (rgba.size() != static_cast<unsigned>(dim * dim)) return 1;
    std::uint32_t hash = 2166136261u;
    for (auto px : rgba) hash = (hash ^ px) * 16777619u;
    // First hash in each pair is the uncompressed front end. The pause
    // menu uses vector quantisation, so a few grey levels differ.
    if (small ? (hash != 0x27db3e2eu && hash != 0x01d138f3u)
              : (hash != 0x2d3ec7f1u && hash != 0x031a2069u)) return 1;

    // The original 1555 atlas has one-bit alpha, grey antialiasing and
    // opaque white gutters. Derive subpixel coverage from its grey channel.
    // Restrict work to the occupied columns and rows of the packed sheet.
    constexpr int scale = 4;
    const int w = small ? 14*17 : 9*25;
    const int h = small ? 9*17 : 21*24;
    const int pitch = w + 2;
    std::vector<float> ink((h+2)*pitch);
    const int line = small ? 17 : 24;
    for (int top = 0; top < h; top += line) {
        for (int x = 0; x < w; ++x) {
            // Padding columns are fully opaque. Interior highlights can
            // be pure white too, so do not discard individual white pixels.
            bool gutter = true;
            for (int y = top; y < top+line-1; ++y)
                if (!(rgba[y*dim+x] >> 24)) { gutter = false; break; }
            if (gutter) continue;
            for (int y = top; y < top+line-1; ++y)
                ink[(y+1)*pitch+x+1] = static_cast<float>(rgba[y*dim+x] & 255u);
        }
    }
    // Round off the original staircase before reconstructing the
    // antialiased edge at four times the resolution.
    std::vector<float> mask(ink.size());
    const float a = small ? .15f : .115f;
    const float b = 1.f - 2*a;
    for (int y=1; y<=h; ++y)
        for (int x=1; x<=w; ++x) {
            const int i = y*pitch+x;
            auto row = [&](int k){ return ink[k]*b + (ink[k-1]+ink[k+1])*a; };
            mask[i] = row(i)*b + (row(i-pitch)+row(i+pitch))*a;
        }
    const int out = dim*scale;
    std::vector<std::uint32_t> result(out*out);
    for (int y=0; y<h*scale; ++y) {
        const int iy = (y+2)/scale;
        const float dy = (static_cast<float>((y+2)%scale)+.5f)/scale;
        for (int x=0; x<w*scale; ++x) {
            const int ix = (x+2)/scale;
            const float dx = (static_cast<float>((x+2)%scale)+.5f)/scale;
            const int i = iy*pitch+ix;
            auto row = [&](int k){return mask[k] + (mask[k+1]-mask[k])*dx;};
            const float value = row(i)*(1-dy) + row(i+pitch)*dy;
            result[y*out+x] = menu_pixel(value);
        }
    }
    rgba.swap(result);
    return scale;
}
}  // namespace utdc::type
