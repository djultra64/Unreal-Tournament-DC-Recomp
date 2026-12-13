#pragma once
#include <cstdint>
#include <string_view>
namespace dream::render { struct Frame; struct Polygon; }
namespace utdc::type {
enum class Font { Small, Body, Title };
// Call before editing a guest menu and before viewport::widen.
// Character widths and textures come from the player's NTSC-U disc.
bool begin(const dream::render::Frame& frame);
bool ready();
char glyph(const dream::render::Frame& frame, const dream::render::Polygon& polygon);
float width(Font font, std::string_view label, float height);
void text(dream::render::Frame& frame, Font font, std::string_view label, float x, float y,
          float height, std::uint32_t argb);
void finish(dream::render::Frame& frame);
}  // namespace utdc::type
