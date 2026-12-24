#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>

namespace dream {
class Memory;
namespace sh4 { struct Ctx; }
}

namespace utdc {
void set_wide(bool enabled);
// Start the session log and leave the reason of a crash in it. Call this on the
// game's thread: a stack overflow there needs a stack to report from.
void watch_crashes(const char* path, const dream::sh4::Ctx& c, dream::Memory& m);
void log_crash(const char* reason);
// Called on every vblank, writes every five seconds of device time.
void log_progress(std::uint64_t frame, std::uint64_t cycles, std::uint64_t renders);
inline unsigned renderHeight = 0;
inline bool fast = false;
inline bool unlocked = false;
inline bool benchmark = false;
inline unsigned cpuDivider = 1;
inline unsigned fraction = 0;

// UT displays its map-load tile while the SH-4 unpacks and links a level.
// Give this work more CPU cycles per device tick. The startup logos use
// the same tile, so wait for an ordinary screen before enabling the boost.
struct MapLoadClock {
    bool ready = false;
    unsigned restore = 0;
    static constexpr unsigned boost = 7;

    void update(bool loading) {
        if (!loading) {
            ready = true;
            // Keep a timing change made by the game during a load.
            if (restore && cpuDivider == boost) {
                cpuDivider = restore;
                fraction = 0;
            }
            restore = 0;
        } else if (ready && !restore) {
            restore = cpuDivider;
            cpuDivider = boost;
            fraction = 0;
        }
    }
};

// A game update, unlike a menu or a loading screen, can drive a variable
// video interval. UInput marks it when the local player has a valid pawn.
inline unsigned activeFrames = 0;
inline std::uint64_t scanCycles = 0;
inline void note_game_input() {
    if (unlocked)
        activeFrames = 6;
}

// The guest still ticks at NTSC speed on a 30/50 Hz TV. Skip only
// surplus presentations, never input, rendering, audio or simulation.
struct Presentation {
    double hz = 0;
    double fraction = 0;
    bool due(double seconds) {
        if (hz < 1 || hz >= 59.9 || seconds <= 0) {
            fraction = 0;
            return true;
        }
        fraction += std::min(1., seconds*hz);
        if (fraction < 1) return false;
        fraction -= 1;
        return true;
    }
};

// Only the scan-out timing changes. AICA, TMU, RTC and the wall-clock pacer
// still count 200 MHz device cycles. A short moving average keeps isolated
// shader/IO stalls from making the camera oscillate between two rates.
inline void update_video_period(std::uint64_t original, unsigned lines, double work, double hz = 0) {
    if (!unlocked)
        return;
    if (!activeFrames || !lines) {
        scanCycles = 0;
        return;
    }
    --activeFrames;
    const auto budget = static_cast<double>(original);
    // Stay just below refresh instead of filling the synchronized queue.
    // Never ask for a period longer than the original Dreamcast frame.
    const double minimum = hz >= 1 ? std::clamp(200e6 * 1.001 / (hz * lines), 1., budget) : 1.;
    const double sample = std::clamp(work * 200e6 * 1.08 / lines, minimum, budget);
    const double prev = scanCycles ? static_cast<double>(scanCycles) : budget;
    const double weight = sample > prev ? 0.22 : 0.08;
    scanCycles = static_cast<std::uint64_t>(std::max(minimum, prev + (sample - prev) * weight) + 0.5);
}

// Convert only elapsed SH-4 work to device cycles. Keep the video scan,
// sound, timers and the real-time pacing clock on the same 200 MHz timeline.
inline void sync_cpu(std::uint64_t& cycles, std::uint64_t now) {
    if (cpuDivider == 1 || cycles <= now)
        return;
    const auto work = cycles - now + fraction;
    cycles = now + work / cpuDivider;
    fraction = static_cast<unsigned>(work % cpuDivider);
}

inline void measure(std::uint64_t presented, std::uint64_t rendered, bool fromRenderer) {
    if (!benchmark || presented < 2000)
        return;
    using Clock = std::chrono::steady_clock;
    constexpr unsigned interval = 300;
    const auto now = Clock::now();
    static auto start = now;
    static auto last = now;
    static std::uint64_t previous = rendered;
    static unsigned fresh = 0;
    static std::array<double, interval> times{};
    if (presented == 2000)
        return;
    const auto index = (presented - 2001) % interval;
    times[index] = std::chrono::duration<double, std::milli>(now - last).count();
    last = now;
    if (fromRenderer && rendered != previous)
        ++fresh;
    previous = rendered;
    if (index == interval - 1) {
        const double seconds = std::chrono::duration<double>(now - start).count();
        std::sort(times.begin(), times.end());
        std::printf("Combat %llu: %u new renders in %.3f s = %.2f fps, %u repeats, p95 %.2f ms\n",
                    static_cast<unsigned long long>(presented), fresh, seconds,
                    fresh / seconds, interval - fresh, times[interval * 95 / 100 - 1]);
        std::fflush(stdout);
        fresh = 0;
        start = now;
    }
}
}
