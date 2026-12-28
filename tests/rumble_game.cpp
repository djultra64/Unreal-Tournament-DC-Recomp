// Run in Quick Play with no other controllers and a fresh profile.
// Observe the motors through SDL, independently of the port's event detection.
#include "rumble.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {
class RumbleTest final : public dream::host::Extension {
    SDL_JoystickID id{};
    SDL_Gamepad* pad{};
    unsigned pulses = 0;
    bool complete = false;
    const bool muted = std::getenv("UTDC_EXPECT_MUTE") != nullptr;
    const bool combat = std::getenv("UTDC_TEST_COMBAT") != nullptr;
    int weakest = 100, strongest = 0;
    bool death = false, aftershock = false, blast = false;
    Uint16 last_high = 0;

    void record(Uint16 low, Uint16 high) {
        if (!low && !high) return;
        ++pulses;
        std::printf("Test motors: %u / %u\n", low, high);
        if (!combat) return;
        // In the Babylon benchmark the bots deal hits of different strength, a
        // death and a rocket with its rolling tail. Which come first varies.
        auto matches = [&](utdc::rumble::Effect effect) {
            return low == 65535 * effect.low / 100 && high == 65535 * effect.high / 100;
        };
        for (int damage = 1; damage <= 100; ++damage) {
            if (!matches(utdc::rumble::hit(static_cast<float>(damage)))) continue;
            weakest = std::min(weakest, damage);
            strongest = std::max(strongest, damage);
        }
        const auto knockout = utdc::rumble::death();
        death |= matches(knockout);
        aftershock |= death && !high && low == 65535 * knockout.tail_low / 100;
        blast |= !high && low == last_high;
        last_high = high;
    }

    static void check(bool ok, const char* reason) {
        if (ok) return;
        std::fprintf(stderr, "Rumble test failed: %s\n", reason);
        std::exit(2);
    }

public:
    const char* name() const override { return "UT weapon rumble test"; }
    void on_start(dream::System&) override {
        check(!SDL_HasGamepad(), "requires all ports free");
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "UT test motors";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.userdata = this;
        desc.Rumble = [](void* user, Uint16 low, Uint16 high) {
            static_cast<RumbleTest*>(user)->record(low, high);
            return true;
        };
        id = SDL_AttachVirtualJoystick(&desc);
        pad = SDL_OpenGamepad(id);
        check(pad, "virtual gamepad");
    }

    void on_vblank(dream::System& sys) override {
        if (combat) {
            if (strongest > weakest && death && aftershock && blast) {
                complete = true;
                dream::host::host_controls().quit();
            }
            return;
        }
        const auto f = sys.spg.frames();
        auto* joy = SDL_GetGamepadJoystick(pad);
        // Join, release, wait for the Enforcer, then fire two separate shots.
        const bool fire = (f >= 1900 && f < 1910) || (f >= 2160 && f < 2170) ||
                          (f >= 2280 && f < 2290);
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, fire ? 32767 : -32768);
        SDL_UpdateJoysticks();
        if (f == 2150) check(!pulses, "joining or drawing the weapon vibrated");
        if (f == 2240) check(pulses == (muted ? 0u : 1u), "first Enforcer shot");
        if (f == 2380) {
            check(pulses == (muted ? 0u : 2u), "second Enforcer shot");
            complete = true;
            dream::host::host_controls().quit();
        }
    }

    void on_stop(dream::System&, const char*) override {
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
        check(complete, combat ? "missing hit, death or explosion" : "run ended early");
        std::printf("Rumble test passed (%u pulses on virtual pad)\n", pulses);
    }
};
RumbleTest test;
dream::host::Register registration(test);
}
