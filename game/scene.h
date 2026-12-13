#pragma once

#include <algorithm>

#include "dream/render/display_list.h"

namespace utdc {

// UT submits even the solid BSP and meshes to the translucent list. A base
// surface writes depth, its lightmap tests EQUAL at the same depth, and the
// water blends over the result. Sorting entire strips by their farthest
// vertex breaks this ordering as the camera moves. Keep the regular renderer
// for the menu and loading images, which can share the BSP's base material.
inline bool scene_depth(const dream::render::Frame& frame) {
    const auto& list = frame.lists[static_cast<unsigned>(dream::render::ListType::Translucent)];
    return std::any_of(list.begin(), list.end(), [](const dream::render::Polygon& poly) {
        return poly.isp == 0x54000020u || poly.isp == 0x90000008u;
    });
}

} // namespace utdc
