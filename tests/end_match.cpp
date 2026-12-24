// Isolated SDL integration test, fresh VMU, --menu --bots 7 --rtc-seed 1
// --60fps --max-frames 9000. Repeat with UTDC_TEST_PAD=1. Do not inject a
// map change or script Dreamcast buttons. Navigation goes through SDL.
// Allow 420 more frames for navigation after the bots finish the match.
// Set UTDC_TEST_REMATCH=1 and allow 15500 frames for a second match.
#include "controls.h"
#include "native_menu.h"
#include "dream/runtime/host_ext.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace utdc::controls;
using utdc::native::mainMenu;

void check(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "UT match end test failed: %s\n", what);
    std::exit(2);
}

class EndMatch final : public dream::host::Extension {
    bool rematch = std::getenv("UTDC_TEST_REMATCH");
    std::uint64_t start_frame = 0;
    bool keyboard = !std::getenv("UTDC_TEST_PAD");
    SDL_JoystickID id{};
    SDL_Gamepad* pad = nullptr;
    std::uint64_t returned = 0;
    std::uint16_t initial_row = 0;
    bool complete = false;

    void attach() {
        check(!SDL_HasGamepad(), "requires all gamepad ports free");
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "UT match end test";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        id = SDL_AttachVirtualJoystick(&desc);
        pad = SDL_OpenGamepad(id);
        check(pad, "virtual gamepad");
    }

    void detach() {
        SDL_CloseGamepad(pad);
        pad = nullptr;
        check(SDL_DetachVirtualJoystick(id), "detach gamepad");
    }

public:
    const char* name() const override { return "UT natural match end test"; }
    void on_start(dream::System&) override { attach(); }
    void on_stop(dream::System&, const char*) override {
        if (pad) detach();
        check(complete, "test ended without menu navigation");
        std::printf("Input: natural match end passed (%s)\n", keyboard ? "keyboard" : "gamepad");
    }

    void on_vblank(dream::System& sys) override {
        auto f = sys.spg.frames() - start_frame;
        if (start_frame) {
            // The returning menu needs 90 ticks per page. Rejoin the same
            // skill/score sequence at tick 810 once Game Setup is ready.
            if (f < 930) {
                const auto t = f - 390;
                SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(pad), SDL_GAMEPAD_BUTTON_SOUTH,
                                             t >= 90 && t <= 460 && t % 90 < 8);
                SDL_UpdateJoysticks();
                return;
            }
            f -= 120;
        }
        const auto held = [f](unsigned start, unsigned length = 8) {
            return f >= start && f < start + length;
        };
        const auto key = [f](unsigned start, SDL_Scancode code) {
            if (f != start && f != start + 8) return;
            SDL_Event ev{};
            ev.type = f == start ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            ev.key.down = f == start;
            ev.key.scancode = code;
            ev.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false);
            check(SDL_PushEvent(&ev), "key event");
        };
        // Select Play with the desired device. After spawning, unplug and
        // reconnect the pad with a new ID while the bots are still playing.
        if (keyboard) {
            key(2070, SDL_SCANCODE_RETURN);
            if (f == 2600 || f == 2628) {
                SDL_Event ev{};
                ev.type = f == 2600 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                ev.button.down = f == 2600;
                ev.button.button = SDL_BUTTON_LEFT;
                check(SDL_PushEvent(&ev), "mouse event");
            }
        }
        if (f == 2900) detach();
        if (f == 2970) attach();
        if (f >= 2300 && f <= 3100)
            check(match_locked() && method() == (keyboard ? Device::Keyboard : Device::Gamepad),
                  "input method changed during match");
        if (!pad) return;

        const auto screen = utdc::native::current(sys.memory);
        if (f > 3100 && !returned && screen.name == mainMenu && screen.selected) {
            returned = f;
            initial_row = screen.selected;
            check(!match_locked() && !menu_open(), "input locked in main menu");
            std::printf("Input: main menu at frame %llu\n",
                        static_cast<unsigned long long>(sys.spg.frames()));
        }
        auto* joy = SDL_GetGamepadJoystick(pad);
        const auto elapsed = returned ? f - returned : 0;
        // Practice -> Deathmatch -> Babylon. Inhuman skill, five frags.
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START, held(320));
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH,
            held(390) || held(460) || held(530) || held(600) || held(670) || held(740) ||
            held(880) || held(1510) || held(1650) || held(1860) || (!keyboard && held(2070)) ||
            (elapsed >= 340 && elapsed < 348));
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_UP,
            held(950) || held(1020) || held(1090) || held(1160) ||
            held(1230) || held(1300) || held(1370) || held(1440));
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
            held(810) || held(1580) || held(1720) || held(1790) || held(1930) || held(2000) ||
            (elapsed >= 140 && elapsed < 148));
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
                                    !keyboard && held(2600, 28) ? 32767 : -32768);
        SDL_UpdateJoysticks();

        if (elapsed == 210)
            check(screen.name == mainMenu && screen.selected && screen.selected != initial_row &&
                  method() == Device::Gamepad, "D-pad failed after match");
        if (returned) key(static_cast<unsigned>(returned + 240), SDL_SCANCODE_UP);
        if (elapsed == 310)
            check(screen.name == mainMenu && screen.selected == initial_row &&
                  method() == Device::Keyboard, "keyboard failed after match");
        if (elapsed == 420) {
            check(screen.name && screen.name != mainMenu && method() == Device::Gamepad,
                  "gamepad Accept failed after match");
            if (rematch) {
                // Practice was selected with A at returned+340. Start this
                // round at the equivalent point in the cold-boot timeline.
                start_frame = returned + 340 - 390;
                returned = 0;
                keyboard = !keyboard;
                rematch = false;
                std::printf("Input: starting second game with the other device\n");
            } else {
                complete = true;
            }
        }
    }
};

EndMatch test;
dream::host::Register registration(test);
} // namespace
