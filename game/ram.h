#pragma once

#include <cstdint>

namespace utdc {
// The SH-4 sets 64 MB aside for main memory. The console filled 16 of them and
// the port fills them all (memory.patch), so a guest pointer can go this far.
inline constexpr std::uint32_t ramEnd = 0x90000000u;
}  // namespace utdc
