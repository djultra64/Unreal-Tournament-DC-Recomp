// Isolated NTSC-U fixture. Use separate, fresh profiles for on, off and mouse.
// UTDC_AIM_TEST=on|off|mouse. First boot with UTDC_AIM_SETUP=1 --menu
// --max-frames 3450 to save through Options. Restart the same profile without
// UTDC_AIM_SETUP, using --quick --max-frames 2040. Both runs use --60fps
// --rtc-seed 1 --bots default --no-audio --rumble 0 and no physical gamepads.
#include "controls.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
using namespace utdc::controls;
void check(bool value, const char* reason) {
    if (value) return;
    std::fprintf(stderr, "Auto Aim test failed: %s\n", reason);
    std::exit(2);
}

class AutoAimTest final : public dream::host::Extension {
    SDL_JoystickID id{};
    SDL_Gamepad* pad{};
    const bool setup = std::getenv("UTDC_AIM_SETUP");
    bool mouse = false, off = false, complete = false;

public:
    const char* name() const override { return "UT Auto Aim test"; }
    void on_start(dream::System&) override {
        check(!SDL_HasGamepad(), "requires all ports free");
        const char* mode = std::getenv("UTDC_AIM_TEST");
        check(mode, "set UTDC_AIM_TEST to on, off or mouse");
        mouse = std::string_view(mode) == "mouse";
        off = std::string_view(mode) == "off";
        check(off || mouse || std::string_view(mode) == "on", "invalid test mode");
        if (mouse && !setup) return;
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "UT Auto Aim test";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        id = SDL_AttachVirtualJoystick(&desc);
        pad = SDL_OpenGamepad(id);
        check(pad, "virtual gamepad");
    }

    void on_stop(dream::System&, const char*) override {
        if (pad) {
            SDL_CloseGamepad(pad);
            SDL_DetachVirtualJoystick(id);
        }
        check(complete, "expected a completed menu setup or a shot in Babylon");
    }

    void on_vblank(dream::System& sys) override {
        const auto f = sys.spg.frames();
        auto* joy = pad ? SDL_GetGamepadJoystick(pad) : nullptr;
        if (setup) {
            const auto held = [f](unsigned t) { return f >= t && f < t + 8; };
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START, held(550));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
                held(640) || held(730) || held(820) || held(1000) || held(1360) || held(1450) || held(1630));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, held(1270));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_LEFT, held(1720));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, held(1900) || held(1990));
            // Accept changes, leave Options, then start Practice. Returning
            // to the main menu alone does not commit the VMU on this build.
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_UP,
                held(2080) || held(2170) || held(2260) || held(2890));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH,
                held(910) || held(1090) || held(1180) || (off && held(1540)) || held(1810) ||
                held(2350) || held(2440) || held(2530) || held(2620) || held(2710) || held(2800) || held(2980));
            SDL_UpdateJoysticks();
            if (f == 3400) complete = match_locked();
            return;
        }

        const bool fire = (f >= 1900 && f < 1910) || f >= 1950;
        if (mouse) {
            if (f == 1900 || f == 1910 || f == 1950) {
                SDL_Event e{};
                e.type = fire ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                e.button.down = fire;
                e.button.button = SDL_BUTTON_LEFT;
                check(SDL_PushEvent(&e), "mouse click");
            }
            if (f == 1978) {
                SDL_Event e{};
                e.type = SDL_EVENT_MOUSE_MOTION;
                e.motion.xrel = -50;
                check(SDL_PushEvent(&e), "mouse turn");
            }
        } else {
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_LEFT, f >= 120 && f < 127);
            SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, fire ? 32767 : -32768);
            SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHTX, f >= 1978 && f < 1982 ? -28000 : 0);
            SDL_UpdateJoysticks();
        }
        if (complete || f < 1985 || f > 2007) return;
        check(match_locked() && method() == (mouse ? Device::Keyboard : Device::Gamepad), "input route");

        // The quick boot with this seed has a stable local DCViewport.
        // Inspect ViewRotation and the first nonzero Weapon.AdjustedAim.
        auto& mem = sys.memory;
        constexpr unsigned view = 0x8ca695e0;
        const auto valid = [](unsigned a) { return a >= 0x8c000000 && a < 0x8cfff000 && a % 4 == 0; };
        const auto pawn = mem.read32(view + 48);
        check(valid(pawn) && mem.read32(pawn + 0x458) == view, "quick-boot viewport changed");
        check(mem.read8(view + 0x102) == !off, "saved menu setting");
        const auto weapon = mem.read32(pawn + 0x2c4);
        if (!valid(weapon)) return;
        const auto angle = [&mem](unsigned a) { return static_cast<std::int16_t>(mem.read16(a)); };
        const auto pitch = angle(pawn + 0x2d0), yaw = angle(pawn + 0x2d4);
        const auto adjustedPitch = angle(weapon + 0x37c), adjustedYaw = angle(weapon + 0x380);
        if (!adjustedPitch && !adjustedYaw) return;
        std::printf("Auto Aim: frame=%u camera=(%d,%d) adjusted=(%d,%d)\n",
                    unsigned(f), pitch, yaw, adjustedPitch, adjustedYaw);
        check(pitch == 0 && yaw < -100, "camera not turned left");
        if (mouse || off)
            check(pitch == adjustedPitch && yaw == adjustedYaw, "manual aim redirected");
        else
            check(adjustedYaw > 0 && adjustedPitch < 0, "native assistance absent");
        complete = true;
    }
};
AutoAimTest test;
dream::host::Register registration(test);
}
