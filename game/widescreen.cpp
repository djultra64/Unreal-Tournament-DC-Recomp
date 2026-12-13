#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "dream/render/display_list.h"
#include "dream/runtime/host_ext.h"
#include "dreamcomp/hook.h"
#include "utdc.h"
#include "viewport.h"
#include "scene.h"
#include "settings.h"
#include "controls.h"

DC_HOOK_ENTRY(wait_for_buffer) {
    // The Katana back-buffer wait calls a no-op until an interrupt frees a
    // buffer. Skip only that call site, up to the next scheduled device event.
    if (utdc::fast && c.pr == 0x8c1add2au && m.read32(c.r[15] + 8) == 0x8c1a8284u &&
        c.next_event > c.cycles && c.next_event - c.cycles < 100000u) {
        c.cycles += (c.next_event - c.cycles) * utdc::cpuDivider;
    }
    return false;
}

namespace {

class Widescreen final : public dream::host::Extension {
public:
    bool enabled = false;
    bool projectedScene = false;
    unsigned views = 0;
    utdc::viewport::SplitScreen split;
    utdc::MapLoadClock mapLoad;

    const char* name() const override { return "UT Dreamcast widescreen"; }

    void adjust_args(std::vector<std::string>& args) override {
        // The last aspect switch wins, so the launcher can supply a default.
        std::erase_if(args, [this](const std::string& arg) {
            if (arg == "--benchmark") {
                utdc::benchmark = true;
                return true;
            }
            if (arg != "--wide" && arg != "--4-3")
                return false;
            enabled = arg == "--wide";
            return true;
        });
        if (enabled)
            args.insert(args.end(), {"--render-aspect", "1.77777778"});
    }

    void usage(std::FILE* out) override {
        std::fputs("  --game FILE            NTSC-U Dreamcast CHD or GDI\n"
                   "  --verify               verify the disc without opening a window\n"
                   "  Options                Video and Game, Controller, Keyboard and Mouse\n"
                   "  --resolution HEIGHT    720, 1080, 1440 or 2160\n"
                   "  --frame-rate MODE      original, 60 or unlocked\n"
                   "  --vsync / --no-vsync   synchronize presentation to the display (default on)\n"
                   "  --quick / --menu       Babylon with bots or regular game menus\n"
                   "  --bots N               Practice bots (0 to 7 or default)\n"
                   "  --unlock-all / --normal-progress   show all maps and ladders or use saved progress\n"
                   "  --windowed             override fullscreen preference\n", out);
        std::fputs("  --wide / --4-3         16:9 (one or two players) or original view\n", out);
        std::fputs("  --uhd                  render at 3840x2160 in widescreen\n"
                   "  --original-fps / --60fps / --unlocked   original, 60 or adaptive scan-out\n"
                   "  --benchmark            scripted combat and 300-frame timing intervals\n", out);
    }

    void on_stop(dream::System&, const char*) override {
        if (enabled)
            std::printf("16:9: %u camera views widened\n", views);
    }

    void on_frame(dream::render::Frame& frame) override {
        const auto view = utdc::splitQueue.view();
        mapLoad.update(view == utdc::View::full && !projectedScene &&
                       utdc::viewport::is_loading_screen(frame));
        if (view != utdc::View::full) {
            split.draw(frame, enabled, view);
            return;
        }
        split.reset();
        // The paused arena can still submit a camera before its menu.
        if (!projectedScene || utdc::controls::menu_open()) utdc::draw_options(frame);
        if (!enabled)
            return;
        // A delayed STARTRENDER can arrive without a new projection hook.
        utdc::viewport::widen(frame, projectedScene || (!utdc::fast && utdc::scene_depth(frame)));
        projectedScene = false;
    }
};

Widescreen widescreen;
dream::host::Register registration(widescreen);
}

void utdc::set_wide(bool enabled) {
    widescreen.enabled = enabled;
    widescreen.projectedScene = false;
    widescreen.split.reset();
}

DC_HOOK_EXIT(projection_tangent) {
    // US v1.000, ComputeRenderSize: FR0 holds tan(FOV / 2) and R9
    // references the scene node. Widen before UE calculates its clip planes.
    if (c.pr != 0x8c0a3fe0u)
        return;
    const auto width = m.read32(c.r[9] + 0xa8);
    const auto height = m.read32(c.r[9] + 0xac);
    // NTSC-U reserves ten lines at each end. Two players have separate
    // 640 x 230 scene nodes and projection centres, including in 4:3.
    auto view = utdc::View::full;
    if (width == 640 && height == 230 && m.read32(c.r[9] + 0xb0) == 0) {
        const auto top = m.read32(c.r[9] + 0xb4);
        if (top == 10) view = utdc::View::upper;
        if (top == 240) view = utdc::View::lower;
    }
    if (width == 640 && (height == 460 || height == 480 || view != utdc::View::full)) {
        // End the boost before processing the first playable scene.
        widescreen.mapLoad.update(false);
        utdc::splitQueue.camera(view, !utdc::fast);
        if (utdc::fast)
            utdc::cpuDivider = utdc::scanCycles ? 7 : 3;
        if (!widescreen.enabled)
            return;
        c.fr[0] *= utdc::viewport::aspectGain;
        widescreen.projectedScene = view == utdc::View::full;
        ++widescreen.views;
    }
}
