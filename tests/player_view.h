#pragma once
#include "ram.h"
#include "dream/runtime/memory.h"

// The first player's DCViewport. It and its pawn point at each other, and the
// heap, whose blocks start at multiples of 32, decides where they are.
inline std::uint32_t find_viewport(dream::Memory& m) {
    const auto valid = [](std::uint32_t a) { return a >= 0x8c280000u && a < utdc::ramEnd && a % 4 == 0; };
    for (std::uint32_t view = 0x8c280000u; view < utdc::ramEnd; view += 32)
        if (const auto pawn = m.read32(view + 48); valid(pawn) && m.read32(pawn + 0x458) == view &&
                                                   !m.read16(view + 0x100) && valid(m.read32(view + 24)))
            return view;
    return 0;
}
