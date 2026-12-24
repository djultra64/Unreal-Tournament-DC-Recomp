#pragma once
#include "bindings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace dream { class System; }
namespace dream::maple { class Controller; }
namespace dream::render::vk { class Window; }

namespace utdc::controls {

struct Stick { float x = 0, y = 0; };
struct Sticks { Stick move, look; };

// NTSC-U returns to Menu via Exit Game, but travels to PSX2Entry.unr
// with match parameters after a natural finish. Match the whole map name,
// ignoring case and the query string. Never scan an unbounded guest string.
inline bool frontend_url(auto read_byte) {
    const auto map_is = [&](std::string_view name) {
        unsigned i = 0;
        for (char expected : name) {
            auto ch = read_byte(i++);
            if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
            if (ch != expected) return false;
        }
        const auto end = read_byte(i);
        return end == 0 || end == '?';
    };
    return map_is("menu") || map_is("psx2entry.unr");
}

// Frontend navigation may select either source. The first level URL
// snapshots it; pause, death, map travel and device removal cannot replace it.
struct MatchRoute {
    Device selected = Device::Keyboard;
    bool locked = false, chosen = false;
    void intent(Device d) {
        if (!locked) {
            selected = d;
            chosen = true;
        }
    }
    void start(Device fallback) {
        if (locked) return;
        if (!chosen) selected = fallback;
        locked = true;
    }
    void leave() { locked = false; }
    bool accepts(Device d) const { return !locked || selected == d; }
};

// Relative motion already represents a distance accumulated since the last
// input update. Scaling it by DeltaSeconds again would couple aim to FPS.
inline Stick mouse_axes(float x, float y, int sensitivity, bool invert) {
    const float gain = static_cast<float>(sensitivity) * 0.00038f;
    return {x * gain, y * (invert ? gain : -gain)};
}

// SDL compacts its gamepad list after disconnection. While playing,
// preserve occupied ports first, then assign new IDs to any empty slots.
struct PadPorts {
    using List = std::array<std::uint32_t, 4>;
    List devices{}, connected{};
    unsigned reserved = 0;
    void sync(const List& ids, bool locked) {
        connected = ids;
        if (!locked) {
            devices = {};
            reserved = 0;
        }
        for (auto& id : devices)
            if (std::find(ids.begin(), ids.end(), id) == ids.end()) id = 0;
        for (auto id : ids) {
            if (!id || std::find(devices.begin(), devices.end(), id) != devices.end()) continue;
            auto slot = std::find(devices.begin(), devices.end(), 0u);
            if (slot == devices.end()) break;
            *slot = id;
            reserved = std::max(reserved, static_cast<unsigned>(slot - devices.begin()) + 1);
        }
    }
    unsigned output(unsigned port) const {
        if (port >= devices.size() || !devices[port]) return 4;
        auto it = std::find(connected.begin(), connected.end(), devices[port]);
        return static_cast<unsigned>(it - connected.begin());
    }
};

// Only arm once the first live player input is read. During a load, the
// relative motion reported by SDL must not become a single huge first turn.
struct MouseMotion {
    bool ready = false;
    Stick distance{};
    void add(float x, float y) {
        if (!ready) return;
        distance.x += x;
        distance.y += y;
    }
    Stick consume() {
        ready = true;
        const auto result = distance;
        distance = {};
        return result;
    }
};

// PlayerInput eases the view to level while bSnapLevel is set, but gives up at
// the next vertical look input. A moving mouse would stop a tap half way. Each
// update scales the pitch by 1 - 12 dt and snaps it to 0 below 1000 units, so
// a quarter of a second is enough from straight up or down at any frame rate.
struct CenterView {
    float elapsed = 0;
    bool step(bool held, float seconds) {
        elapsed = held || (elapsed > 0 && elapsed < 0.25f) ? elapsed + seconds : 0;
        return elapsed > 0;
    }
};

// High-resolution wheel events may be fractional or contain several steps.
// Each queued step gets three pressed and three released NTSC polls.
struct Wheel {
    std::array<int, 24> steps{};
    unsigned first = 0, count = 0, delay = 0;
    float remainder = 0;
    void add(float delta) {
        if (!std::isfinite(delta)) return;
        const float sum = remainder + std::clamp(delta, -24.0f, 24.0f);
        const int whole = static_cast<int>(sum);
        remainder = sum - static_cast<float>(whole);
        for (int i = 0; i < std::abs(whole) && count < steps.size(); ++i) {
            steps[(first + count) % steps.size()] = whole < 0 ? -1 : 1;
            ++count;
        }
    }
    int take() {
        if (delay) {
            --delay;
            return 0;
        }
        if (!count) return 0;
        const int direction = steps[first];
        --count;
        first = (first + 1) % static_cast<unsigned>(steps.size());
        delay = 5;
        return direction;
    }
};

unsigned ports(unsigned connected);
unsigned rumble_port(unsigned port);
std::uint16_t scripted_buttons(std::uint16_t buttons);
void update_mouse_capture();

// Keep the input's direction. Rescale from the edge of the dead zone to the
// unit circle, including for pads whose hardware gate is square.
inline Stick normalize(std::int16_t x, std::int16_t y, int deadzone_percent) {
    const float dx = x / (x < 0 ? 32768.0f : 32767.0f);
    const float dy = y / (y < 0 ? 32768.0f : 32767.0f);
    const float length = std::sqrt(dx * dx + dy * dy);
    const float dead = static_cast<float>(std::clamp(deadzone_percent, 0, 99)) * 0.01f;
    if (length <= dead)
        return {};
    const float scale = (std::min(length, 1.0f) - dead) / ((1.0f - dead) * length);
    return {dx * scale, dy * scale};
}

// Same units as the held-key aliases in the NTSC-U USER.INI. UInput::ReadInput
// will apply 20 / DeltaSeconds to the accumulated input before PlayerInput.
// Order: aStrafe, aBaseY, aBaseX, aLookUp. SDL positive Y points down.
inline std::array<float, 4> axes(const Sticks& s, float seconds, bool invert_y) {
    return {s.move.x * 300.0f * seconds, -s.move.y * 300.0f * seconds,
            s.look.x * 150.0f * seconds, s.look.y * (invert_y ? 70.0f : -70.0f) * seconds};
}

// UT repeats held menu directions. Convert a deflection to a short D-pad
// press, and require neutral before accepting another or entering a menu.
struct MenuNavigation {
    enum Direction { None, Up, Down, Left, Right };
    Direction direction = None;
    unsigned remaining = 0;
    bool analog_ready = false, digital_ready = false;

    Direction step(int x, int y, Direction digital) {
        const int magnitude = std::max(std::abs(x), std::abs(y));
        if (digital == None) {
            digital_ready = true;
            if (magnitude <= 20) analog_ready = true;
        }
        const bool pressed = digital != None ? digital_ready : analog_ready && magnitude >= 64;
        if (pressed) {
            // A held analog direction cannot suppress fresh D-pad presses.
            analog_ready = false;
            digital_ready = digital == None;
            direction = digital;
            if (direction == None)
                direction = std::abs(y) >= std::abs(x) ? (y < 0 ? Up : Down)
                                                       : (x < 0 ? Left : Right);
            remaining = 3;  // span a poll at the original 30 Hz
        }
        if (!remaining)
            return None;
        --remaining;
        return direction;
    }
};

// Back + Start held for 1.2 seconds exits. A tap has no guest binding by default.
struct Shortcut {
    enum class Action { None, Quit };
    std::uint32_t device = 0;
    std::uint64_t since = 0;
    bool both = false;

    Action update(std::uint32_t id, bool back, bool start, std::uint64_t now) {
        if (device != id || !id) {
            *this = {};
            device = id;
        }
        if (!back) {
            both = false;
            return Action::None;
        }
        if (start) {
            if (!both)
                since = now;
            both = true;
            if (now - since >= 1200)
                return Action::Quit;
        } else {
            both = false;
        }
        return Action::None;
    }
};

void apply_settings(dream::System& sys, bool dual, bool invert);
bool menu_open();
bool poll(dream::render::vk::Window& window);
void sample(const dream::render::vk::Window& window,
            const std::array<dream::maple::Controller*, 4>& pads, std::uint64_t frame);

}  // namespace utdc::controls
