#pragma once

#include <cstdint>
#include <string_view>

namespace utdc::rumble {
// SDL's instance IDs survive a reorder of the list of connected gamepads.
using PadId = std::uint32_t;

// The runtime's --rumble limit applies to gameplay and menu previews alike.
void set_limit(float scale);
bool enabled();
const char* preview(PadId source, int percent);
void stop_preview();

// Ordered by priority. The native Jump Pack is a fallback for effects that
// are not already covered by a more precise hit or explosion event.
enum class Kind { None, Shot, Native, Blast, Hit, Death };
struct Effect {
    Kind kind = Kind::None;
    int low = 0, high = 0; // motor strengths, percent
    unsigned ms = 0;
    int tail_low = 0;
    unsigned tail_ms = 0;
};

// Only these script calls can produce feedback. Ignore the rest before
// resolving the player, weapon and parameters on the emulation thread.
enum class Event {
    None, PlayFiring, PlayRepeatFiring, PlayAltFiring, TraceFire, TraceAltFire,
    ProjectileFire, PlayRFiring, Slash, ThrowTarget, Translocate, HurtRadius, PlayHit, PlayDeathHit
};
Event script_event(std::string_view name);
Effect recoil(std::string_view weapon, Event event);
Effect hit(float damage);
Effect blast(float damage, float radius, float distance);
Effect death();

// One track per local player. Deadlines use SDL's monotonic clock, never
// the emulated display rate or the number of guest controller polls.
class Track {
    PadId id = 0;
    Effect active;
    std::uint64_t until = 0;
    int strength = 0;
    bool warned = false;
    void output(unsigned ms);

public:
    void bind(PadId pad);
    void play(Effect effect, int percent, std::uint64_t now);
    void native(float power, unsigned ms, int percent, std::uint64_t now);
    void tick(std::uint64_t now);
    void stop();
};
} // namespace utdc::rumble
