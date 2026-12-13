#include "typography.h"
#include "font_filter.h"
#include "dream/runtime/system.h"
#include "dream/runtime/host_ext.h"
#include "dream/render/display_list.h"
#include <memory>
#include <cstdlib>
#include <cstdio>
#include <cmath>
using namespace dream::render;
using namespace utdc::type;
static void check(bool ok, const char* line) {
    if (!ok) { std::fprintf(stderr, "%s\n", line); std::exit(1); }
}
static void strip(Frame& f, unsigned tsp, unsigned tcw, float width, float height,
                  float u1, float v1) {
    Polygon p;
    p.count = 4; p.isp = 0x84000020u; p.tsp = tsp; p.tcw = tcw;
    p.first = static_cast<unsigned>(f.vertices.size());
    f.lists[2].push_back(p);
    for (unsigned i = 0; i < 4; ++i)
        f.vertices.push_back({i&1 ? width : 0, i&2 ? height : 0, 1.01f, i&1 ? u1 : 0, i&2 ? v1 : 0});
}
int main() {
    auto sys = std::make_unique<dream::System>();
    for (auto* e : dream::host::extensions()) e->on_start(*sys);
    Frame f;
    strip(f, 0x949004f6, 0x4009fa30, 512, 512.f/12, 1, 1.f/12);
    check(!begin(f), "a title alone is not a font");
    auto& m = sys->memory;
    for (unsigned i = 0; i < 10; ++i) {
        m.write8(0x8c20bbf4u+i, static_cast<unsigned char>('0'+i));
        m.write8(0x8c27a40cu+i, 10);
        m.write8(0x8c20bc7cu+i, static_cast<unsigned char>('0'+i));
        m.write8(0x8c27a48cu+i, 18);
    }
    strip(f, 0x949004f6, 0x400a1218, 19, 25, 19.f/512, 23.f/512);
    // The footer exits before the main menu fades. Only body glyphs
    // remain in the display list, with the native row's changing alpha.
    Frame fading=f;
    check(!begin(fading), "footer is gone");
    text(fading,Font::Body,"12",110,271,25,0x63cccccc);
    text(fading,Font::Small,"42",110,430,17,0xffffffff);
    check(fading.lists[2].size()==4 && fading.vertices[8].base==0x63cccccc,
          "keep the fading row without reusing a missing font");
    finish(fading);
    check(fading.lists[2][0].tsp & 0x2000, "header filter changed while fading");
    strip(f, 0x2c9024ed, 0x400a48c0, 11, 18, 11.f/256, 16.f/256);
    check(begin(f) && ready(), "bind two guest fonts");
    check(!glyph(f, f.lists[2][0]), "title is an image");
    check(glyph(f, f.lists[2][1]) == '0' && glyph(f, f.lists[2][2]) == '0', "read character");
    check(width(Font::Body,"01",25) == 36 && width(Font::Small,"01",18) == 20,
          "advance widths in native coordinates");
    text(f, Font::Small,"12",110,60,9,0xffabcdef);
    check(f.lists[2].size()==5 && glyph(f, f.lists[2][3])=='1' && glyph(f,f.lists[2][4])=='2',
          "append text with native atlas coordinates");
    check(f.vertices[16].x == 115 && f.vertices[16].y == 60 && f.vertices[16].base == 0xffabcdef,
          "scale origin and colour");
    finish(f);
    check((f.lists[2][1].tsp & 0x2000) != 0, "linear filtering on font only");
    check((f.lists[2][0].tsp & 0x2000) != 0, "headings retain their artwork with linear filtering");
    check(cache_flag(0x949024ed) != cache_flag(0x2c9024ed) &&
          cache_flag(0x949024f6) && !cache_flag(0x949004f6), "distinct cache keys for refined text");
    check(menu_pixel(0)==0 && menu_pixel(255)==0xffffffffu, "clear background and white highlights");
    unsigned previous = 0;
    for (int grey=1; grey<=255; ++grey) {
        const unsigned pixel = menu_pixel(float(grey));
        check((pixel&255)>=(previous&255) && (pixel>>24)>=(previous>>24), "preserve grey ordering");
        previous = pixel;
    }
    check((menu_pixel(68)&255)>15 && (menu_pixel(68)>>24)<190 &&
          (menu_pixel(170)&255)<235, "avoid a black ring or clipped strokes on intermediate greys");
    Frame empty;
    check(!begin(empty) && !ready(), "discard stale atlases after leaving menu");
    text(empty,Font::Body,"42",1,1,25,0xffffffff);
    check(empty.vertices.empty(), "no accidental draw when fonts not loaded");
    std::vector<std::uint32_t> unrelated(256 * 256, 0xff221144);
    const auto before = unrelated;
    check(refine(unrelated, 0x949024edu) == 1 && unrelated == before,
          "other textures at recycled addresses remain untouched");
    for (auto* e : dream::host::extensions()) e->on_stop(*sys, "test");
    check(!begin(f), "no font access after shutdown");
}
