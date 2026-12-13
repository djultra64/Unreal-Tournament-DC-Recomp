#pragma once

#include <cstdint>
#include <vector>

namespace utdc {

enum class View { full, upper, lower };

// NTSC-U can start the next Tile Accelerator list before STARTRENDER
// consumes the previous one. This happens both between players and when a
// single full-screen view switches parameter banks during a heavy scene.
class SplitQueue {
    using Stream = std::vector<std::uint32_t>;
    View pending = View::full;
    Stream upper, previous;
    bool projected = false;
    bool original = false;
    bool retain = false;
    bool scenePass = false;

public:
    void camera(View view, bool originalTiming = false) {
        pending = view;
        projected = view == View::full;
        if (projected)
            upper.clear();
        if (!projected || original != originalTiming) {
            previous.clear();
            retain = false;
        }
        original = originalTiming;
        // A second projection in the sky pass still belongs to this bank.
        if (projected && original)
            retain = true;
    }

    // Both sky and world close their own translucent list. Only the
    // one after TA_LIST_CONT finishes a camera view.
    void begin_scene() noexcept { scenePass = true; }

    void before_reset(Stream& words, bool complete = true) noexcept {
        scenePass = false;
        if (!complete || words.empty())
            return;
        if (pending == View::upper && upper.empty())
            upper.swap(words);
        else if (retain) {
            previous.swap(words);
            retain = false;
        }
    }

    View view() const { return upper.empty() ? pending : View::upper; }
    Stream& next(Stream& live, bool otherBank = false) {
        if (!upper.empty())
            return upper;
        if (pending == View::full && otherBank && !previous.empty())
            return previous;
        return live;
    }

    // In 60 FPS and unlocked modes the live list usually finishes early.
    // A heavier view can still cross STARTRENDER. Keep accepting its
    // vertices until end-of-list, then queue that bank at the next reset.
    // If neither bank is ready, keep the last picture on screen.
    Stream* select(Stream& live, bool otherBank, bool complete) {
        // Menu animations can also span a bank switch. Their translucent
        // list must be closed, but they don't have a separate sky pass.
        if (pending == View::full && otherBank) {
            if (!complete || (projected && !scenePass)) {
                retain = true;
                return previous.empty() ? nullptr : &previous;
            }
            if (!original)
                return &live;
        }
        return &next(live, otherBank);
    }

    void consumed(Stream& words) {
        if (view() == View::full) {
            // Leave a partially filled live list intact when consuming the
            // other bank. A list already rendered must not be queued again.
            if (&words != &previous)
                retain = projected = false;
            previous.clear();
            return;
        }
        if (view() == pending)
            pending = View::full;
        words.clear();
    }
};

inline SplitQueue splitQueue;

} // namespace utdc
