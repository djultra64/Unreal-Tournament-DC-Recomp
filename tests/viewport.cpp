#include "viewport.h"
#include "scene.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using dream::render::Frame;
using dream::render::Polygon;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

void quad(Frame& frame, float left, float top, float right, float bottom,
          float depth, unsigned isp, unsigned tsp = 0) {
    Polygon p;
    p.first = static_cast<unsigned>(frame.vertices.size());
    p.count = 4;
    p.isp = isp;
    p.tsp = tsp;
    p.pcw = tsp ? 0x828c0118u : 0x828c0110u;
    frame.lists[2].push_back(p);
    for (float y : {top, bottom})
        for (float x : {left, right})
            frame.vertices.push_back({x, y, depth, 0, 0, 0xff000000u});
}

void scene_depth() {
    Frame f;
    quad(f, 0, 20, 640, 468, 0.001f, 0x90000020u, 0x2080247fu);
    check(!utdc::scene_depth(f), "loading image mistaken for BSP");
    f = {};
    quad(f, 0, 0, 640, 480, 1, 0x84000020u, 0x2c9024edu);
    check(!utdc::scene_depth(f), "menu must retain normal blending");
    quad(f, 0, 220, 640, 460, 0.01f, 0x90000020u, 0x20802464u);
    quad(f, 0, 220, 640, 460, 0.01f, 0x54000020u, 0x489024d2u);
    check(utdc::scene_depth(f), "BSP lightmaps must test against the base surface depth");
    f = {};
    quad(f, 0, 0, 640, 480, 0.03f, 0x90000008u, 0x20802464u);
    check(utdc::scene_depth(f), "mesh depth lost with the camera against a wall");
}

void world() {
    Frame f;
    quad(f, 0.5f, 60.5f, 640.5f, 420.5f, 0.02f, 0x90000020u, 0x20802464u);
    quad(f, 200, 120.5f, 232, 144.5f, 1.25f, 0x84000008u, 0x2c9024d2u);
    auto& shadow = f.modifiers.emplace_back();
    shadow.x[0] = 0.5f;
    shadow.y[0] = 60.5f;
    shadow.z[0] = 0.02f;
    utdc::viewport::widen(f, true);
    const auto& v = f.vertices;
    check(v[0].x == 0 && v[0].y == 0.5f && v[3].x == 640 && v[3].y == 480.5f,
          "3D view must preserve the vertical FOV and the original pixel centres");
    check(shadow.x[0] == v[0].x && shadow.y[0] == v[0].y && shadow.z[0] == v[0].z,
          "shadow diverged from the shaded face");
    check(v[4].x == 199.5f && v[4].y == 80.5f && v[4].z == 1.25f,
          "translucent near mesh treated as Canvas");
}

void overlays() {
    Frame f;
    constexpr unsigned flat = 0xf4000002u;
    quad(f, 0, 0, 640, 11, 1e6f, flat);
    quad(f, 0, 0, 2, 480, 1e6f, flat);
    quad(f, 638, 0, 640, 480, 1e6f, flat);
    quad(f, 0, 470, 640, 480, 1e6f, flat);
    quad(f, 0, 0, 640, 480, 1, flat);
    quad(f, 0, 10, 640, 470, 1, 0x84000020u, 0x2c9024edu);
    quad(f, 100, 0, 120, 11, 1e6f, flat);
    utdc::viewport::widen(f, true);
    const auto& v = f.vertices;
    for (unsigned i = 0; i < 16; ++i)
        check(v[i].x < 0, "overscan mask visible");
    for (unsigned i : {16u, 20u})
        check(v[i].x == 0 && v[i].y == 0 && v[i + 3].x == 640 && v[i + 3].y == 480,
              "full-screen effect reduced to 4:3");
    check(v[24].x > 0, "unrelated black rectangle discarded");
}

void hud() {
    Frame f;
    quad(f, 496, 28, 624, 57, 1.004f, 0x84000020u, 0x2c9024e4u);
    quad(f, 527, 34, 600, 47, 1.006f, 0x80000020u, 0x94802464u);
    quad(f, 16, 420, 121, 455, 1.007f, 0x84000020u, 0x2c9024e4u);
    quad(f, 121, 421, 153, 453, 1.009f, 0x80000020u, 0x94802452u);
    quad(f, 304, 224, 336, 256, 1, 0x84000020u, 0x2c9024d2u);
    utdc::viewport::widen(f, true);
    const auto& v = f.vertices;
    check(v[3].x == 628 && v[4].x - v[0].x == 31 * 0.75f, "misaligned health bar");
    check(v[8].x == 12 && v[11].x == v[12].x, "misaligned score and rank");
    check(v[16].x == 308 && v[19].x == 332 && v[19].y - v[16].y == 32,
          "reticle off centre or stretched");
}

void menu() {
    Frame f;
    quad(f, 0, 20, 256, 276, 0.001f, 0x84000020u, 0x2c9024edu);
    quad(f, 256, 20, 512, 276, 0.001f, 0x84000020u, 0x2c9024edu);
    quad(f, 0, 422, 640, 486, 1, 0x84000020u, 0x2c9024dbu);
    quad(f, 265, 143, 284, 168, 1, 0x84000020u, 0x949004f6u);
    quad(f, 13, 430, 25, 447, 1, 0x84000020u, 0x2c9024edu);
    f.vertices[17].u = f.vertices[19].u = 12.0f / 256;
    f.vertices[18].v = f.vertices[19].v = 16.0f / 256;
    utdc::viewport::widen(f, false);
    const auto& v = f.vertices;
    check(v[0].x == 0 && v[1].x == v[4].x && v[1].y == v[4].y &&
          std::abs(v[3].y - v[0].y - 256 * utdc::viewport::aspectGain) < 1e-4f,
          "menu tiles separated or warped");
    check(v[8].x == 0 && v[11].x == 640, "menu highlight letterboxed");
    check(v[15].x - v[12].x == 19 * 0.75f && v[12].y == 143, "menu text warped");
    check(v[16].u == 0.5f / 256 && v[19].u == 11.5f / 256 &&
          v[16].v == 0.5f / 256 && v[19].v == 15.5f / 256 &&
          v[19].x - v[16].x == 11 * 0.75f, "font atlas separator leaking into glyph");
}

void loading() {
    Frame f;
    quad(f, 0, 20, 640, 468, 1, 0x90000020u, 0x2080247fu);
    check(utdc::viewport::is_loading_screen(f), "missing plain load screen");
    quad(f, 214, 425, 320, 436, 1.1f, 0x90000020u, 0x2080247fu);
    check(utdc::viewport::is_loading_screen(f), "missing progressing load screen");
    check(f.vertices[0].y == 20 && f.vertices[3].x == 640 && f.vertices.size() == 8,
          "4:3 detection changed the illustration");
    auto menu = f;
    menu.vertices[3].x = 620;
    check(!utdc::viewport::is_loading_screen(menu), "different art mistaken for map load");
    utdc::viewport::widen(f, false);
    const auto& v = f.vertices;
    check(f.lists[2].size() == 4 && v.size() == 16 &&
          v[8].x == 0 && v[9].x == v[0].x && v[12].x == v[1].x && v[13].x == 640,
          "loading illustration has a gap at the sides");
    check(v[0].y == 0 && std::abs(v[3].y - 480) < 1e-4f &&
          std::abs((v[3].x - v[0].x) * utdc::viewport::aspectGain - 640.0f * 480 / 448) < 1e-4f,
          "loading art distorted");
    check(v[5].x == 320 && std::abs(v[4].y - 405.0f * 480 / 448) < 1e-4f,
          "progress bar detached from the loading illustration");
}

void submissions() {
    using utdc::View;
    utdc::SplitQueue queue;
    std::vector<std::uint32_t> words{11};
    queue.camera(View::full, false);
    queue.before_reset(words);
    queue.consumed(queue.next(words));
    check(words.size() == 1 && words.front() == 11, "single-player TA stream changed");

    queue.camera(View::upper);
    queue.before_reset(words);
    check(words.empty(), "upper stream not retained at TA reset");
    words.push_back(22);
    queue.camera(View::lower);
    queue.before_reset(words);
    check(queue.view() == View::upper && queue.next(words).front() == 11,
          "lower camera replaced the first stream");
    queue.consumed(queue.next(words));
    check(queue.view() == View::lower && queue.next(words).front() == 22,
          "lost second stream");
    queue.consumed(queue.next(words));
    check(words.empty() && queue.view() == View::full, "TA queue not drained");

    queue.camera(View::upper);
    words.push_back(33);
    queue.before_reset(words);
    queue.camera(View::full);
    check(queue.next(words).empty(), "stale camera on pause");

    queue.camera(View::full, true);
    words = {44, 45};
    queue.before_reset(words);
    queue.camera(View::full, true);
    words = {55};  // The opposite TA bank is still being built.
    check(queue.next(words, true).size() == 2 && queue.next(words, true)[0] == 44,
          "lost a finished full-screen list during TA reset");
    queue.consumed(queue.next(words, true));
    check(words.size() == 1 && words.front() == 55, "consumed the live TA bank");
    check(queue.next(words, true).front() == 55, "reused an old full-screen list");
    queue.before_reset(words);
    words = {66};
    check(queue.next(words, false).front() == 66, "fresh in-bank submission displaced");
    queue.consumed(words);
    queue.camera(View::upper);
    words.clear();
    check(queue.next(words, true).empty(), "stale full-screen list leaked into split mode");
    queue.camera(View::full, true);
    words = {77};
    queue.before_reset(words);
    queue.camera(View::full, false);
    check(queue.next(words, true).empty(), "stale TA bank after a frame-rate change");

    // Face and Face2 can start a render of the opposite bank while
    // the TA is still receiving the next tower, even in fast mode.
    words = {100};
    queue.camera(View::full, false);
    check(queue.select(words, true, false) == nullptr, "incomplete base rendered above the sky");
    // The sky can project another camera and close its own list
    // before TA_LIST_CONT. Neither marks the whole scene as ready.
    check(queue.select(words, true, true) == nullptr, "sky pass replaced the complete scene");
    queue.camera(View::full, false);
    queue.begin_scene();
    words.push_back(101);
    queue.before_reset(words);
    check(words.empty(), "late complete bank discarded");
    queue.camera(View::full, false);
    words = {200};
    auto* ready = queue.select(words, true, false);
    check(ready && ready->size() == 2 && ready->front() == 100, "finished tower replaced by partial scene");
    queue.consumed(*ready);
    check(words.front() == 200, "unfinished bank overwritten");
    queue.begin_scene();
    words.push_back(201);
    queue.before_reset(words);
    queue.camera(View::full, false);
    queue.begin_scene();
    words = {300, 301};
    check(queue.select(words, true, true) == &words, "delayed input once TA caught up");
    queue.consumed(words);
    queue.before_reset(words);
    check(words.size() == 2, "already rendered bank was queued again");
    check(queue.select(words, true, true) == &words, "menu incorrectly requires a sky pass");
    check(!queue.select(words, true, false), "presented a partially drawn menu");
    words.push_back(302);
    queue.before_reset(words);
    words = {400};
    ready = queue.select(words, true, false);
    check(ready && ready->size() == 3 && ready->back() == 302, "lost completed menu animation");
    queue.consumed(*ready);
    check(words.size() == 1 && words.front() == 400, "overwrote the next menu");
    queue.before_reset(words);
    words = {500, 501};
    check(queue.select(words, true, true) == &words, "held a menu after the TA caught up");
    queue.consumed(words);
    queue.camera(View::full, false);
    check(queue.select(words, false, false) == &words, "same-bank render delayed");
    queue.camera(View::upper);
    queue.before_reset(words);
    queue.camera(View::lower);
    check(queue.select(words, true, false) == &queue.next(words), "other bank lost first viewport");
}

void split_screen() {
    using utdc::View;
    utdc::viewport::SplitScreen split;
    Frame f;
    for (auto view : {View::upper, View::lower}) {
        f = {};
        const float y = (view == View::upper) ? 0 : 230;
        quad(f, 0.5f, 35.5f + y, 640.5f, 215.5f + y, 0.02f, 0x90000020u, 0x20802464u);
        quad(f, 0, 10 + y, 640, 240 + y, 1, 0xf4000002u);
        quad(f, 560, 28 + y, 624, 44 + y, 1.004f, 0x84000020u, 0x2c9024e4u);
        quad(f, 16, 202 + y, 85, 222 + y, 1.007f, 0x84000020u, 0x2c9024e4u);
        f.modifiers.emplace_back().y[0] = 125.5f + y;
        split.draw(f, true, view);
    }
    const auto& v = f.vertices;
    const auto& list = f.lists[2];
    check(v.size() == 32 && list.size() == 8 && list[4].first == 16,
          "two-player lists not combined or incorrectly indexed");
    check(v[0].x == 0 && v[3].x == 640 && v[0].y == 5.5f && v[19].y == 475.5f,
          "split projection stretched or recentered");
    check(f.modifiers.size() == 2 && f.modifiers[1].header != f.modifiers[0].header &&
          f.modifiers[1].y[0] == 355.5f, "lost lower shadow");
    check(v[4].y == 0 && v[7].y == 240 && v[20].y == 240 && v[23].y == 480,
          "flash cropped or spilled into other camera");
    for (unsigned i : {0u, 16u})
        check(v[i+11].x == 628 && v[i+12].x == 12, "two-player HUD alignment");
    for (const auto& p : list)
        check(p.tile_clip == 2 && p.clip_x0 == 0 && p.clip_x1 == 640 &&
              p.clip_y0 == (p.first < 16 ? 0 : 240) && p.clip_y1 == p.clip_y0 + 240,
              "missing camera scissor");
    f = {};
    split.draw(f, true, View::lower);
    check(f.vertices.size() == 32, "background-only pass erased other player");
    split.reset();
    f = {};
    quad(f, 0.5f, 10.5f, 640.5f, 240.5f, 0.02f, 0x90000020u);
    quad(f, 16, 202, 85, 222, 1.007f, 0x84000020u, 0x2c9024e4u);
    split.draw(f, false, View::upper);
    check(f.vertices.size() == 8 && f.vertices[0].x == 0.5f && f.vertices[4].x == 16,
          "4:3 geometry altered or stale lower view");
}
} // namespace

int main() {
    scene_depth();
    world();
    overlays();
    hud();
    menu();
    loading();
    submissions();
    split_screen();
}
