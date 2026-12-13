// Cold boot with a fresh VMU, --menu --bots 0 --rtc-seed 1 --60fps --max-frames 3560.
// Run twice on a private display with no physical controllers. Set UTDC_TEST_PAD=1
// on the second run. The other input source stays active throughout both matches.
#include "controls.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace utdc::controls;

void check(bool ok, const char* message) {
    if (ok) return;
    std::fprintf(stderr, "UT input test failed: %s\n", message);
    std::exit(2);
}

void send(SDL_Event ev) {
    check(SDL_PushEvent(&ev), "SDL event queue");
}

class TestDevice final : public dream::host::Extension {
    SDL_JoystickID id{};
    SDL_Gamepad* pad = nullptr;
    const bool keyboard = !std::getenv("UTDC_TEST_PAD");
    bool complete = false;
    std::array<std::uint8_t, 63> presets{};
public:
    const char* name() const override { return "UT method selection integration test"; }

    void on_start(dream::System&) override {
        check(!SDL_HasGamepad(), "requires all gamepad ports free");
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "UT input test";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        id = SDL_AttachVirtualJoystick(&desc);
        pad = SDL_OpenGamepad(id);
        check(pad, "virtual gamepad");
    }

    void on_stop(dream::System&, const char*) override {
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
        check(complete, "test was interrupted");
        std::printf("Input: %s test passed\n", keyboard ? "keyboard and mouse" : "gamepad");
    }

    void on_vblank(dream::System& sys) override {
        const auto frame = sys.spg.frames();
        auto* joy = SDL_GetGamepadJoystick(pad);
        const auto held = [frame](unsigned start, unsigned duration = 9) {
            return frame >= start && frame < start + duration;
        };
        const auto key = [frame](unsigned start, SDL_Scancode code, unsigned duration = 9) {
            if (frame != start && frame != start + duration) return;
            SDL_Event ev{};
            ev.type = frame == start ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            ev.key.down = frame == start;
            ev.key.scancode = code;
            ev.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false);
            send(ev);
        };
        const auto motion = [](float x, float y) {
            SDL_Event ev{};
            ev.type = SDL_EVENT_MOUSE_MOTION;
            ev.motion.xrel = x;
            ev.motion.yrel = y;
            send(ev);
        };
        if (keyboard) {
            // Touch the pad before selecting with Return. Its second Start
            // attempt must neither resume the game nor change the selection.
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_LEFT, held(440));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START, held(1800) || held(2380));
            SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHTX, held(1500, 480) ? 26000 : 0);
            for (unsigned start : {550u, 650u, 730u, 810u, 890u, 970u, 1050u, 1210u})
                key(start, SDL_SCANCODE_RETURN);
            if (frame == 1128 || frame == 1131 || frame == 2110) {
                SDL_Event ev{};
                ev.type = SDL_EVENT_MOUSE_WHEEL;
                ev.wheel.y = frame == 2110 ? -2.0f : 0.5f;
                send(ev);
            }
            if (frame == 1240) motion(1000, 500); // discarded while loading
            if (frame == 1650 || frame == 1665) {
                SDL_Event ev{};
                ev.type = frame == 1650 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                ev.button.button = SDL_BUTTON_LEFT;
                ev.button.down = frame == 1650;
                send(ev);
            }
            key(1740, SDL_SCANCODE_W, 65);
            key(1810, SDL_SCANCODE_SPACE);
            key(1880, SDL_SCANCODE_C, 40);
            key(1930, SDL_SCANCODE_TAB, 40);
            if (held(2000, 40)) motion(22, -9);
            key(2250, SDL_SCANCODE_ESCAPE);
            key(2510, SDL_SCANCODE_RETURN);
            // Pause again, choose Exit Game, confirm Yes.
            key(2730, SDL_SCANCODE_ESCAPE);
            key(2950, SDL_SCANCODE_S);
            key(3030, SDL_SCANCODE_S);
            key(3110, SDL_SCANCODE_RETURN);
            key(3190, SDL_SCANCODE_A);
            key(3270, SDL_SCANCODE_RETURN);
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_DOWN, held(3450));
        } else {
            key(440, SDL_SCANCODE_LEFT);
            key(1800, SDL_SCANCODE_ESCAPE);
            key(2380, SDL_SCANCODE_RETURN);
            key(1500, SDL_SCANCODE_D, 480);
            if (held(1500, 480)) motion(100, 50);
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START,
                                         held(550) || held(2250) || held(2730));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_UP, held(1130));
            SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, held(1650, 15) ? 32767 : -32768);
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH,
                held(650) || held(730) || held(810) || held(890) || held(970) || held(1050) ||
                held(1210) || held(1810) || held(2510) || held(3110) || held(3270));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, held(1880, 40));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_NORTH, held(1930, 40));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, held(2000, 8));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, held(2100, 8));
            SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, held(2160, 20) ? 32767 : -32768);
            // A slightly off-center analog stick must not block the D-pad.
            SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTX, held(2780, 370) ? 8400 : 0);
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_DOWN, held(2950) || held(3030));
            SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_LEFT, held(3190));
            key(3450, SDL_SCANCODE_S);
        }
        const Device selected = keyboard ? Device::Keyboard : Device::Gamepad;
        if (frame == 1160 || frame == 3400) {
            for (unsigned i = 0; i < presets.size(); ++i) {
                const auto value = sys.memory.read8(0x8c27ac20u + i);
                if (frame == 1160) presets[i] = value;
                else check(presets[i] == value, "guest presets not restored");
            }
        }
        if (frame == 500) check(!match_locked() && method() != selected, "initial device");
        if (frame == 1160) check(!match_locked() && method() == selected, "frontend switch");
        if (frame >= 1380 && frame <= 3200)
            check(match_locked() && method() == selected, "match input changed");
        if (frame == 2070 || frame == 2610) check(!menu_open(), "unexpected pause");
        if (frame == 2340 || frame == 2460 || frame == 2810) check(menu_open(), "expected pause");
        if (frame == 3400) check(!match_locked() && !menu_open(), "Exit Game");
        if (frame == 3510) {
            check(!match_locked() && method() != selected, "frontend switch after match");
            complete = true;
        }
    }
};
TestDevice device;
dream::host::Register registered(device);
} // namespace
