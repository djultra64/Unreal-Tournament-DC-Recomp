#include "typography.h"
#include "dream/render/display_list.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace utdc::type {
namespace {
using namespace dream::render;
using List = std::vector<Polygon>;
constexpr auto translucent = static_cast<unsigned>(ListType::Translucent);

// NTSC-U CFont constructor at 8c17bf60 and draw loop at 8c1815a0.
// The text bytes, widths and two atlases remain in the player's disc image.
// Font sheets are column-major. Each quad includes one extra column and
// the line spacing is two pixels larger than its sampled height.
struct Face {
    unsigned size, columns, rows, cell, line, chars, widths, tsp;
    Polygon material{};
    std::array<unsigned char, 256> codes{}, indices{}, advances{};
    bool loaded = false;

    bool load(dream::Memory& m) {
        if (loaded) return true;
        if (m.read8(chars) != '0' || m.read8(chars+1) != '1' || !m.read8(widths))
            return false;
        for (unsigned i = 0; i < columns * rows; ++i) {
            const auto code = m.read8(chars+i);
            if (!code || advances[code]) continue;
            const auto advance = m.read8(widths+i);
            if (!advance || advance >= cell) continue;
            indices[code] = static_cast<unsigned char>(i);
            advances[code] = advance;
            codes[i] = code;
        }
        loaded = advances['0'] > 0;
        return loaded;
    }

    unsigned char identify(const Frame& frame, const Polygon& p) const {
        if (p.count != 4 || p.isp != 0x84000020u || p.tsp != tsp ||
            frame.vertices.size() < 4 || p.first > frame.vertices.size() - 4)
            return 0;
        const auto& a = frame.vertices[p.first];
        const auto& b = frame.vertices[p.first+3];
        const float dim = static_cast<float>(size);
        if (a.z < 1 || !(a.u >= 0 && a.u < 1 && a.v >= 0 && a.v < 1) ||
            !(std::abs((b.v-a.v)*dim - static_cast<float>(line-1)) < .05f))
            return 0;
        const auto x = static_cast<unsigned>(a.u*dim + .5f);
        const auto y = static_cast<unsigned>(a.v*dim + .5f);
        if (x % cell || y % line || x / cell >= columns || y / line >= rows) return 0;
        const auto code = codes[x / cell * rows + y / line];
        return std::abs((b.u-a.u)*dim - static_cast<float>(advances[code]+1)) < .05f ? code : 0;
    }
};

struct Fonts final : dream::host::Extension {
    dream::Memory* memory = nullptr;
    Face small{256, 14, 9, 17, 17, 0x8c20bbf4u, 0x8c27a40cu, 0x2c9024edu};
    Face body {512,  9,21, 25, 24, 0x8c20bc7cu, 0x8c27a48cu, 0x949004f6u};
    const char* name() const override { return "UT menu type"; }
    void on_start(dream::System& sys) override {
        memory = &sys.memory;
        small.loaded = body.loaded = false;
        small.material = body.material = {};
    }
    void on_stop(dream::System&, const char*) override { memory = nullptr; }
    Face* face(const Polygon& p) {
        return p.tsp == small.tsp ? &small : p.tsp == body.tsp ? &body : nullptr;
    }
} fonts;
dream::host::Register registration(fonts);

float draw(Frame* frame, Font font, std::string_view str, float x, float y,
           float height, std::uint32_t colour) {
    const auto& f = font == Font::Small ? fonts.small : fonts.body;
    const bool title = font == Font::Title;
    const float scale = height / static_cast<float>(f.line + 1);
    const float tracking = title ? height * .42f : 0;
    const float dim = static_cast<float>(f.size);
    const float left = x;
    for (unsigned char code : str) {
        if (title && code >= 'a' && code <= 'z') code -= 'a' - 'A';
        if (!f.advances[code]) code = '?';
        const auto i = f.indices[code];
        const float w = f.advances[code] + 1.f;
        if (frame && code != ' ') {
            Polygon p = f.material;
            p.first = static_cast<unsigned>(frame->vertices.size());
            const auto u = static_cast<float>(i / f.rows * f.cell);
            const auto v = static_cast<float>(i % f.rows * f.line);
            for (unsigned j = 0; j < 4; ++j) {
                const float dx = (j&1) ? w : 0;
                const float dy = (j&2) ? static_cast<float>(f.line-1) : 0;
                frame->vertices.push_back({x + dx*scale, y + ((j&2) ? height : 0), 256.f,
                                           (u+dx)/dim, (v+dy)/dim, colour, 0});
            }
            frame->lists[translucent].push_back(p);
            ++frame->strips;
            frame->max_z = std::max(frame->max_z, 256.f);
        }
        x += f.advances[code]*scale + tracking;
    }
    return x - left - (str.empty() ? 0 : tracking);
}
}  // namespace

bool begin(const dream::render::Frame& frame) {
    fonts.small.material = fonts.body.material = {};
    if (!fonts.memory) return false;
    for (const auto& p : frame.lists[translucent]) {
        auto* f = fonts.face(p);
        if (!f || f->material.count || p.isp != 0x84000020u || !f->load(*fonts.memory))
            continue;
        if (f->identify(frame, p)) {
            f->material = p;  // Texture allocations move between front end and pause.
            if (ready()) return true;
        }
    }
    return false;
}

bool ready() { return fonts.small.material.count && fonts.body.material.count; }

char glyph(const dream::render::Frame& frame, const dream::render::Polygon& p) {
    const auto* f = fonts.face(p);
    return f && f->material.tcw == p.tcw ? static_cast<char>(f->identify(frame, p)) : '\0';
}

float width(Font font, std::string_view label, float height) {
    return draw(nullptr, font, label, 0, 0, height, 0);
}

void text(dream::render::Frame& frame, Font font, std::string_view label, float x, float y,
          float height, std::uint32_t argb) {
    const auto& face = font == Font::Small ? fonts.small : fonts.body;
    if (!face.material.count || height <= 0) return;
    if (font == Font::Title)
        draw(&frame, font, label, x + height*.19f, y + height*.16f, height, 0xb3000000u);
    draw(&frame, font, label, x, y, height, argb);
}

void finish(dream::render::Frame& frame) {
    // The original PCW uses nearest filtering for the larger glyphs and
    // additive blending for the smaller ones. Both sheets now have soft
    // coverage in alpha. Sample them linearly and blend over the menu.
    for (auto& p : frame.lists[translucent]) {
        if (glyph(frame, p)) {
            p.tsp = 0x949024c0u | (p.tsp & 63u);
            continue;
        }
        // The gold headers are twelve pre-rendered images in a separate
        // 512x512 sheet. Keep the gradient and shadow supplied on disc.
        if (!fonts.body.material.count || p.tsp != fonts.body.tsp || p.isp != 0x84000020u ||
            p.count != 4 || frame.vertices.size() < 4 || p.first > frame.vertices.size()-4)
            continue;
        const auto& a = frame.vertices[p.first];
        const auto& b = frame.vertices[p.first+3];
        if (a.z >= 1 && a.u == 0 && b.u == 1 && b.x-a.x == 512 &&
            std::abs((b.v-a.v)*12 - 1) < .001f)
            p.tsp |= 0x2000u;
    }
}
}  // namespace utdc::type
