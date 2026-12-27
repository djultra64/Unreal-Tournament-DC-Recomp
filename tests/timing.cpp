#include "utdc.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

static void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

// A fast renderer presents to a 120 Hz TV through a slower, adjustable limiter.
// Include the port's own wait: feeding it back as a cost would make a limit
// stick even after the player removes it.
static void frame_limit(double refresh) {
    using namespace utdc;
    constexpr unsigned base = 6355, lines = 525;
    Presentation display;
    display.hz = refresh;
    scanCycles = 0;
    double wall = 0, guest = 0, last = 0;
    for (double limit : {120., 75., 60., 40., 30., 90., 120.}) {
        double start = 0, device = 0;
        int shown = 0;
        for (int i = 0; i < 720; ++i) {
            if (i == 120) {
                start = wall;
                device = guest;
            }
            const double step = static_cast<double>(scanCycles ? scanCycles : base) * lines / 200e6;
            guest += step;
            constexpr double work = .003;
            wall += work;
            const double idle = std::max(0., guest - wall);
            wall += idle;
            if (display.due(step, wall - guest)) {
                wall = std::max(wall, last + 1 / limit);
                display.observe(wall - last, idle);
                last = wall;
                if (i >= 120) ++shown;
            }
            note_game_input();
            update_video_period(base, lines, work, display.rate());
        }
        const double fps = shown / (wall - start);
        check(std::abs((guest - device) / (wall - start) - 1.) < .005,
              "game clock lost time under a frame limiter");
        check(std::abs(fps - limit) < limit * .015, "did not track a change in frame limit");
    }
    check(std::abs(wall - guest) < .1, "excessive clock drift across limit changes");
}

int main() {
    using namespace utdc;
    constexpr unsigned base = 6355, lines = 525;
    for (bool accelerated : {false, true}) {
        fast = accelerated;
        note_game_input();
        update_video_period(base, lines, 0.004);
        check(scanCycles == 0, "fixed rate changed scan timings");
    }
    MapLoadClock load;
    load.update(true);
    check(cpuDivider == 1, "first boot logo must not change startup timing");
    load.update(false);
    for (unsigned prior : {1u, 3u, 7u}) {
        cpuDivider = prior;
        fraction = 0;
        load.update(true);
        check(cpuDivider >= 5, "map loading did not receive the extra CPU budget");
        auto cycles = std::uint64_t{800};
        sync_cpu(cycles, 100);
        check(cycles == 100 + 700 / cpuDivider, "wrong clock while loading");
        load.update(true);
        load.update(false);
        check(cpuDivider == prior && fraction == 0, "loading leaked into gameplay or menu");
    }
    cpuDivider = 3;
    load.update(true);
    cpuDivider = 1;
    load.update(false);
    check(cpuDivider == 1, "restored an old FPS selection changed during loading");

    unlocked = true;
    update_video_period(base, lines, 0.004);
    check(scanCycles == 0, "startup should use NTSC timing");
    for (int i = 0; i < 200; ++i) {
        note_game_input();
        update_video_period(base, lines, 0.006);
    }
    check(scanCycles > 2400 && scanCycles < 2500, "fast host did not exceed 120 Hz");
    const auto shortLine = scanCycles;
    for (double hz : {30., 50., 59., 59.94, 60., 120., 144., 240.}) {
        Presentation cadence;
        cadence.hz = hz;
        int shown = 0;
        for (int i = 0; i < 600; ++i) {
            note_game_input();
            update_video_period(base, lines, .002, hz);
            if (cadence.due(1.0/59.94)) ++shown;
        }
        const double rate = 200e6/(lines*double(scanCycles));
        check(rate >= 59.9 && rate <= std::max(hz, 60.)+.1, "VSync must leave the NTSC clock intact");
        check(rate >= hz*.99, "high-refresh display underused");
        check(std::abs(shown-600*std::min(1.,hz/59.94))<1.1, "slow display presentation cadence");
    }
    Presentation uncapped;
    check(uncapped.due(.001), "unsynchronized frame skipped");
    scanCycles = shortLine;
    note_game_input();
    update_video_period(base, lines, 0.500);
    check(scanCycles > shortLine && scanCycles < base, "single stall wrecked pacing");
    for (int i = 0; i < 10; ++i)
        update_video_period(base, lines, 0.004);
    check(scanCycles == 0, "menu did not return to original scan-out");
    frame_limit(120.);
    frame_limit(0.);
    for (unsigned ratio : {1u, 3u, 7u}) {
        cpuDivider = ratio;
        fraction = 0;
        std::uint64_t now = 100;
        for (unsigned i = 1; i <= 100; ++i) {
            auto cycles = now + i;
            sync_cpu(cycles, now);
            now = cycles;
        }
        check(now == 100 + 5050 / ratio && fraction == 5050 % ratio, "lost partial SH4 cycles");
    }
}
