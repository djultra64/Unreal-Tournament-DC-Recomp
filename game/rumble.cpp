#include "rumble.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace utdc::rumble {
namespace {
float limit = 1.f;
PadId preview_pad = 0;

void silence(PadId id) {
    if (!id) return;
    if (auto* pad = SDL_GetGamepadFromID(id)) SDL_RumbleGamepad(pad, 0, 0, 0);
}

bool send(SDL_Gamepad* pad, int percent, int low, int high, unsigned ms) {
    const float scale = limit * static_cast<float>(std::clamp(percent, 0, 100)) / 100.f;
    auto level = [scale](int strength) {
        return static_cast<Uint16>(65535.f * scale * static_cast<float>(strength) / 100.f);
    };
    return SDL_RumbleGamepad(pad, level(low), level(high), ms);
}
} // namespace

void set_limit(float scale) { limit = std::clamp(scale, 0.f, 1.f); }
bool enabled() { return limit > 0; }

void stop_preview() { silence(std::exchange(preview_pad, 0)); }

const char* preview(PadId source, int percent) {
    stop_preview();
    if (percent == 0) return "Increase vibration strength to test";
    if (!enabled()) return "Vibration disabled at launch";
    // A mouse click or Enter tests the first open controller. A button
    // press always tests the controller it came from, even in split-screen.
    if (!source) {
        int count = 0;
        auto* ids = SDL_GetGamepads(&count);
        for (int i = 0; ids && i < count && !source; ++i)
            if (SDL_GetGamepadFromID(ids[i])) source = ids[i];
        SDL_free(ids);
    }
    auto* pad = source ? SDL_GetGamepadFromID(source) : nullptr;
    if (!pad) return "Connect a controller to test";
    if (!send(pad, percent, 90, 75, 350)) {
        std::fprintf(stderr, "Vibration test failed: %s\n", SDL_GetError());
        return "Controller could not play vibration";
    }
    preview_pad = source;
    return "Test pulse sent to controller";
}

Event script_event(std::string_view name) {
    if (name == "PlayFiring") return Event::PlayFiring;
    if (name == "PlayRepeatFiring") return Event::PlayRepeatFiring;
    if (name == "PlayAltFiring") return Event::PlayAltFiring;
    if (name == "TraceFire") return Event::TraceFire;
    if (name == "TraceAltFire") return Event::TraceAltFire;
    if (name == "ProjectileFire") return Event::ProjectileFire;
    if (name == "PlayRFiring") return Event::PlayRFiring;
    if (name == "Slash") return Event::Slash;
    if (name == "ThrowTarget") return Event::ThrowTarget;
    if (name == "Translocate") return Event::Translocate;
    if (name == "HurtRadius") return Event::HurtRadius;
    if (name == "PlayHit") return Event::PlayHit;
    if (name == "PlayDeathHit") return Event::PlayDeathHit;
    return Event::None;
}

Effect recoil(std::string_view weapon, Event event) {
    // Listen for the weapon's discharge. Fire and ClientFire can be rejected,
    // and the rocket launcher and Bio Rifle spend ammo while still charging.
    constexpr auto shot = Kind::Shot;
    if (event == Event::PlayFiring || event == Event::PlayRepeatFiring || event == Event::PlayAltFiring) {
        if (weapon == "Enforcer" || weapon == "DoubleEnforcer")
            return event == Event::PlayFiring ? Effect{shot,42,65,110} :
                   event == Event::PlayRepeatFiring ? Effect{shot,34,58,80} : Effect{};
        if (weapon == "UT_FlakCannon" || weapon == "FlakCannon")
            return event == Event::PlayAltFiring ? Effect{shot,78,52,170} : Effect{shot,84,77,155};
        if (weapon == "ImpactHammer" && event == Event::PlayFiring) return {shot,87,41,175};
    } else if (event == Event::TraceFire) {
        if (weapon == "SniperRifle" || weapon == "Rifle") return {shot,69,85,140};
        if (weapon == "ShockRifle" || weapon == "ASMD") return {shot,34,84,125};
        if (weapon == "SuperShockRifle") return {shot,49,97,140};
        if (weapon == "Minigun2" || weapon == "Minigun") return {shot,22,47,56};
        if (weapon == "ChainSaw") return {shot,26,53,90};
    } else if (event == Event::ProjectileFire) {
        if (weapon == "WarHeadLauncher") return {shot,98,72,260};
        if (weapon == "UT_BioRifle" || weapon == "GESBioRifle") return {shot,47,30,125};
        if (weapon == "PulseGun") return {shot,20,55,74};
        if (weapon == "ShockRifle" || weapon == "ASMD") return {shot,56,64,145};
        if (weapon == "Ripper" || weapon == "Razorjack") return {shot,26,73,100};
    } else if (event == Event::PlayRFiring && (weapon == "UT_Eightball" || weapon == "Eightball")) {
        return {shot,92,61,200};
    } else if (event == Event::TraceAltFire && weapon == "ImpactHammer") {
        return {shot,64,38,120};
    } else if (event == Event::Slash && weapon == "ChainSaw") {
        return {shot,58,67,155};
    } else if (weapon == "Translocator") {
        if (event == Event::ThrowTarget) return {shot,17,42,85};
        if (event == Event::Translocate) return {shot,41,76,130};
    }
    return {};
}

Effect hit(float damage) {
    if (!(damage > 0) || !std::isfinite(damage)) return {};
    const auto d = static_cast<unsigned>(std::min(damage, 100.f));
    return {Kind::Hit, 38 + int(d*60/100), 54 + int(d*46/100), 165 + d*2};
}

Effect blast(float damage, float radius, float distance) {
    if (!(damage > 0 && radius > 0 && distance >= 0) ||
        !std::isfinite(damage) || !std::isfinite(radius)) return {};
    // A nearby blast has a short high-frequency attack and a low rolling tail.
    // The shock reaches beyond the damage radius but never across the map.
    const float reach = std::clamp(radius * 3.f, 160.f, 1200.f);
    if (distance >= reach) return {};
    const float level = std::min(damage / 85.f, 1.f) * (1.f - distance / reach);
    const int power = static_cast<int>(level * 100.f);
    if (power < 8) return {};
    return {Kind::Blast, 23 + power*3/4, 12 + power/2, 105, 12 + power/2, 160u + unsigned(power)};
}

Effect death() { return {Kind::Death, 100, 100, 205, 72, 325}; }

void Track::bind(PadId pad) {
    if (pad == id) return;
    stop();
    id = pad;
    warned = false;
}

void Track::stop() {
    if (active.kind != Kind::None) silence(id);
    active = {};
}

void Track::output(unsigned ms) {
    auto* pad = SDL_GetGamepadFromID(id);
    if (pad && send(pad, strength, active.low, active.high, ms)) return;
    if (pad && !warned) {
        std::fprintf(stderr, "Vibration unavailable on controller %u: %s\n", id, SDL_GetError());
        warned = true;
    }
    active = {};
}

void Track::tick(std::uint64_t now) {
    if (active.kind == Kind::None || now < until) return;
    until += active.tail_ms;
    if (now >= until) {
        stop();
        return;
    }
    active.low = active.tail_low;
    active.high = 0;
    active.tail_ms = 0;
    output(static_cast<unsigned>(until - now));
}

void Track::play(Effect effect, int percent, std::uint64_t now) {
    if (!id || effect.kind == Kind::None || percent <= 0 || !enabled()) return;
    tick(now);
    if (effect.kind < active.kind) return;
    // Several projectiles can land together. Keep the stronger impact
    // until it ends, even if a weaker one ran last in the same frame.
    if (effect.kind == active.kind && (effect.kind == Kind::Hit || effect.kind == Kind::Blast) &&
        effect.low <= active.low && effect.high < active.high) return;
    if (active.kind == Kind::Blast && effect.kind == Kind::Hit) {
        // The same explosion can reach the player and cause a direct hit.
        effect.low = std::max(active.low, effect.low);
        effect.tail_low = active.tail_low;
        effect.tail_ms = active.tail_ms;
    }
    active = effect;
    strength = percent;
    until = now + active.ms;
    output(active.ms);
}

void Track::native(float power, unsigned ms, int percent, std::uint64_t now) {
    if (!(power > 0) || !ms) {
        // Guest timers stop their own Jump Pack commands. A stale stop
        // must never cancel a later shot, stronger hit or death effect.
        if (active.kind == Kind::Native) stop();
        return;
    }
    const int level = static_cast<int>(std::min(power,1.f) * 100.f);
    play({Kind::Native,level,level,ms}, percent, now);
}
} // namespace utdc::rumble
