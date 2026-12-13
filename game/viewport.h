#pragma once

#include <algorithm>
#include <cmath>
#include <utility>

#include "dream/render/display_list.h"
#include "split.h"

namespace utdc::viewport {

// The PVR always addresses 640 x 480. An x unit in a 16:9 target is 4/3 of
// a y unit. The scene hook applies this gain to tan(FOV/2) before culling.
constexpr float aspectGain = 4.0f / 3.0f;
constexpr float width = 640, height = 480;
constexpr float centerX = width / 2, centerY = height / 2;

using dream::render::Polygon;
using dream::render::Vertex;

inline void project(float& x, float& y, float cameraY) {
    // ComputeRenderSize uses (size + 1.0001) / 2 for the camera centre.
    // The leftmost clipped vertices arrive at x=0.5. Move this edge to
    // zero to avoid a dark seam at high render resolutions.
    x -= 0.5f;
    y = cameraY + (y - cameraY) * aspectGain;
}

// UT's DrawTile submits a four-corner strip in reading order, unlike
// perspective meshes that happen to cross the HUD's depth at close range.
inline bool tile(const Polygon& p, const Vertex* v) {
    return p.count == 4 && v[0].x == v[2].x && v[1].x == v[3].x &&
           v[0].y == v[1].y && v[2].y == v[3].y &&
           v[0].z == v[1].z && v[0].z == v[2].z && v[0].z == v[3].z;
}

inline bool overscan(const Polygon& p, const Vertex& a, const Vertex& b) {
    // NTSC-U draws these four black rectangles last. The damage flash
    // uses the same ISP state, so never discard a strip by material alone.
    if (p.isp != 0xf4000002u || a.z != 1000000.0f || a.base != 0xff000000u)
        return false;
    if (a.y == 0 && b.y == height)
        return (a.x == 0 && b.x == 2) || (a.x == 638 && b.x == width);
    if (a.x == 0 && b.x == width)
        return (a.y == 0 && b.y == 11) || (a.y == 470 && b.y == height);
    return false;
}

inline float hud_anchor(const Polygon& p, const Vertex& a, const Vertex& b, View view) {
    // Move complete HUD clusters together, including the digits, colour
    // fills and ranking icon. Chat, prompts and the reticle stay centred.
    if (p.pcw != 0x828c0118u || a.z < 1)
        return centerX;
    const bool plate = p.tsp == 0x2c9024e4u;
    if (view != View::full) {
        const float y = a.y - (view == View::lower ? 230.0f : 0.0f);
        if (a.x >= 560 && y >= 28 && y < 59 && (plate || p.tsp == 0x94802464u))
            return width;
        if (y >= 201 && y <= 229 && (plate || p.tsp == 0x2c9024edu || p.tsp == 0x94802452u)) {
            if (a.x >= 568) return width;
            if (b.x <= 85) return 0;
        }
        return centerX;
    }
    const bool number = p.tsp == 0x2c9024edu && a.y == 415 && b.y == 457;
    if (a.x >= 496 && a.y >= 28 && b.y <= 89 && (plate || p.tsp == 0x94802464u))
        return width;
    if (a.y >= 415 && b.y <= 457) {
        if (a.x >= 512 && (plate || number))
            return width;
        if (b.x <= 153 && (plate || number || p.tsp == 0x94802452u))
            return 0;
    }
    return centerX;
}

// The loading illustration and its progress indicator are separate
// DrawTile calls into one texture. Fit both by height with identical
// coordinates. Only the outer margins sample the reflected image edges.
inline bool is_loading_screen(const dream::render::Frame& frame) {
    auto& list = frame.lists[static_cast<unsigned>(dream::render::ListType::Translucent)];
    if (list.empty() || list.size() > 2)
        return false;
    const Polygon image = list.front();
    if (image.tsp != 0x2080247fu || image.isp != 0x90000020u || image.count != 4)
        return false;
    const auto* v = frame.vertices.data() + image.first;
    return tile(image, v) && v[0].x == 0 && v[3].x == width && v[0].y == 20 && v[3].y == 468;
}

inline bool loading_screen(dream::render::Frame& frame) {
    if (!is_loading_screen(frame))
        return false;
    auto& list = frame.lists[static_cast<unsigned>(dream::render::ListType::Translucent)];
    const Polygon image = list.front();
    auto* v = frame.vertices.data() + image.first;
    constexpr float fit = height / 448;
    // Only the top-left 640 x 448 texels contain art. Keep the last
    // column's bright line and the unused rows out of the filter footprint.
    v[1].u = v[3].u = 638.5f / 1024;
    v[2].v = v[3].v = 447.5f / 1024;
    for (const auto& p : list) {
        for (unsigned i = 0; i < p.count; ++i) {
            auto& point = frame.vertices[p.first + i];
            point.x = centerX + (point.x - centerX) * (fit / aspectGain);
            point.y = (point.y - 20) * fit;
        }
    }
    for (unsigned side : {0u, 1u}) {
        Polygon strip = image;
        strip.first = static_cast<unsigned>(frame.vertices.size());
        for (unsigned i = 0; i < 4; ++i) {
            auto edge = frame.vertices[image.first + (i & 2u) + side];
            if ((i & 1u) == side) {
                edge.x = side ? width : 0;
                // Reflect only the narrow background at either edge,
                // leaving both characters entirely in the original image.
                edge.u += (side ? -24.0f : 24.0f) / 1024;
                edge.base = 0xff383838u;
            }
            frame.vertices.push_back(edge);
        }
        list.push_back(strip);
        ++frame.strips;
    }
    return true;
}

// The separators in UT's packed fonts bleed into glyph edges under
// bilinear filtering at non-native resolutions. Clip the half-texel rim
// from both the glyph and the atlas to preserve the positions and spacing.
inline void inset_glyph(const Polygon& p, Vertex* v) {
    if (v[0].z < 1 || p.isp != 0x84000020u ||
        (p.tsp != 0x2c9024edu && p.tsp != 0x949004f6u))
        return;
    const float size = p.tsp == 0x2c9024edu ? 256 : 512;
    const float du = v[3].u - v[0].u, dv = v[3].v - v[0].v;
    if (du * size <= 1 || du * size > 32 || dv * size <= 1 || dv * size > 24)
        return;
    const float dx = (v[3].x - v[0].x) / (du * size);
    const float dy = (v[3].y - v[0].y) / (dv * size);
    for (unsigned i = 0; i < 4; ++i) {
        const float x = (i & 1u) ? -0.5f : 0.5f;
        const float y = (i & 2u) ? -0.5f : 0.5f;
        v[i].u += x / size;
        v[i].v += y / size;
        v[i].x += x * dx;
        v[i].y += y * dy;
    }
}

inline void widen(dream::render::Frame& frame, bool projected, View view = View::full) {
    // Each 230-line half has its own vanishing point.
    const float cameraY = centerY + 0.5f + (view == View::full ? 0 : view == View::upper ? -115 : 115);
    if (!projected && loading_screen(frame))
        return;
    for (const auto& list : frame.lists) {
        for (const auto& p : list) {
            if (!p.count)
                continue;
            Vertex* v = frame.vertices.data() + p.first;
            const auto& first = v[0];
            // Rotating layers of mist under the menu's hexagonal grid.
            if (p.pcw == 0x828c011au && p.tsp == 0x949004edu && first.z < 0.001f) {
                for (unsigned i = 0; i < p.count; ++i)
                    v[i].y = centerY + (v[i].y - centerY) * aspectGain;
                continue;
            }
            float anchor = centerX;
            if (tile(p, v)) {
                const auto& last = v[3];
                if (overscan(p, first, last)) {
                    for (unsigned i = 0; i < 4; ++i)
                        v[i].x = -1;
                    continue;
                }
                // Preserve screen-space flashes, fades and the horizontal
                // selection bars at full width, independent of the camera.
                if (first.x <= 0 && last.x >= width &&
                    (!(p.pcw & 8u) || first.z >= 1)) {
                    if (first.y == 10 && (last.y == 470 || (view == View::upper && last.y == 240)))
                        v[0].y = v[1].y = 0;
                    if (last.y == 470)
                        v[2].y = v[3].y = height;
                    continue;
                }
                // The menu grid and its pulsing cells share the 1/1000
                // plane. Scale both uniformly behind the original labels.
                if (p.isp == 0x84000020u && std::abs(first.z - 0.001f) < 1e-9f &&
                    (p.tsp == 0x2c9024edu || p.tsp == 0x2c9024d2u)) {
                    for (unsigned i = 0; i < 4; ++i)
                        v[i].y = centerY + (v[i].y - centerY) * aspectGain;
                    continue;
                }
                if (projected)
                    anchor = hud_anchor(p, first, last, view);
                inset_glyph(p, v);
            }
            const bool mesh = p.isp == 0x90000008u || p.isp == 0x84000008u;
            const bool world = projected && (mesh || (first.z > 0 && first.z < 1));
            for (unsigned i = 0; i < p.count; ++i) {
                if (world)
                    project(v[i].x, v[i].y, cameraY);
                else
                    v[i].x = anchor + (v[i].x - anchor) / aspectGain;
            }
        }
    }
    // PowerVR modifier volumes have their own vertices. They must track
    // the geometry they shade, even if the frame has no ordinary strips.
    if (projected) {
        for (auto& triangle : frame.modifiers)
            for (unsigned i = 0; i < 3; ++i)
                project(triangle.x[i], triangle.y[i], cameraY);
    }
}

// NTSC-U submits one TA stream per player. Vulkan clears the whole
// target per stream, so draw the most recent pair together, with a
// half-screen scissor to keep HUDs, flashes and meshes on their own side.
struct SplitScreen {
    using Frame = dream::render::Frame;
    Frame halves[2];

    void reset() {
        if (!halves[0].vertices.empty() || !halves[1].vertices.empty()) {
            halves[0] = {};
            halves[1] = {};
        }
    }

    void draw(Frame& frame, bool wide, View view) {
        // The synthetic background plane alone is not a new camera.
        if (frame.vertices.size() > 4) {
            const bool lower = view == View::lower;
            if (wide)
                widen(frame, true, view);
            for (auto& list : frame.lists)
                for (auto& p : list) {
                    p.tile_clip = 2;
                    p.clip_x0 = 0;
                    p.clip_x1 = 640;
                    p.clip_y0 = lower ? 240 : 0;
                    p.clip_y1 = lower ? 480 : 240;
                }
            std::swap(halves[lower ? 1 : 0], frame);
        }
        frame = halves[0];
        const auto& bottom = halves[1];
        const auto base = static_cast<unsigned>(frame.vertices.size());
        frame.vertices.insert(frame.vertices.end(), bottom.vertices.begin(), bottom.vertices.end());
        for (unsigned i = 0; i < frame.lists.size(); ++i) {
            for (auto p : bottom.lists[i]) {
                p.first += base;
                frame.lists[i].push_back(p);
            }
        }
        const auto groups = frame.modifiers.empty() ? 0 : frame.modifiers.back().header + 1;
        for (auto m : bottom.modifiers) {
            m.header += groups;
            frame.modifiers.push_back(m);
        }
        if (base == 0 || (!bottom.vertices.empty() && bottom.min_z < frame.min_z))
            frame.min_z = bottom.min_z;
        frame.max_z = std::max(frame.max_z, bottom.max_z);
        frame.strips += bottom.strips;
        frame.sprites += bottom.sprites;
        frame.dropped_vertices += bottom.dropped_vertices;
        frame.unknown_parameters += bottom.unknown_parameters;
    }
};

} // namespace utdc::viewport
