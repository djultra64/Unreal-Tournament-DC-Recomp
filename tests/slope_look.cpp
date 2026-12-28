// Isolated NTSC-U fixture for Slope Look and Center View. Fresh profile, no
// physical gamepads. UTDC_SLOPE_TEST=off|on|pad with --quick --rtc-seed 1
// --bots 0 --no-audio --rumble 0, --frame-rate original, 60 or unlocked and
// --max-frames 20000. "off" is the mouse default and "pad" the pad default.
// Walks over the stairs beside the first spawn point in Babylon. The mouse
// modes then repeat a flat walk after a respawn and after travel to Deck16.
#include "controls.h"
#include "player_view.h"
#include "settings.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include "dreamcomp/hook.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

namespace {
using namespace utdc::controls;
using Address = std::uint32_t;

class SlopeLookTest final : public dream::host::Extension {
    dream::Memory* m = nullptr;
    SDL_JoystickID id{};
    SDL_Gamepad* pad{};
    bool levelled = false, complete = false;
    Address first = 0, client = 0, view = 0, pawn = 0;
    int moving = 0;
    unsigned step = 0, waited = 0, round = 0, level = 0, walk = 0;
    int pitch = 0, yaw = 0, health = 0, aimed = 0, lowest = 0, highest = 0;

    void check(bool value, const char* reason) {
        if (value) return;
        std::fprintf(stderr, "Slope Look test failed: %s (step %u, round %u, frame %u, pitch %d, yaw %d, "
                     "xyz %.0f,%.0f,%.0f)\n", reason, step, round, waited, pitch, yaw, at(0), at(4), at(8));
        std::exit(2);
    }
    static bool valid(Address a) { return a >= 0x8c000000 && a < utdc::ramEnd && a % 4 == 0; }
    float at(Address axis) { return valid(pawn) ? dreamcomp::read_f32(*m, pawn + 0xd0 + axis) : 0; }
    int angle(Address a) { return static_cast<std::int16_t>(m->read16(pawn + a)); }
    void send(SDL_Event ev) { check(SDL_PushEvent(&ev), "SDL event queue"); }
    void key(SDL_Scancode code, bool down) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        ev.key.down = down;
        ev.key.scancode = code;
        ev.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false);
        send(ev);
    }
    void axis(SDL_GamepadAxis which, int value) {
        SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(pad), which, static_cast<Sint16>(value));
    }
    void fire(bool down) {
        if (pad) return axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, down ? 32767 : -32768);
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        ev.button.button = SDL_BUTTON_LEFT;
        ev.button.down = down;
        send(ev);
    }
    enum Move { Stop, Forward, Back, Left };
    void move(Move direction) {
        if (direction == moving) return;
        if (pad) {
            axis(SDL_GAMEPAD_AXIS_LEFTX, direction == Left ? -32768 : 0);
            axis(SDL_GAMEPAD_AXIS_LEFTY, direction == Forward ? -32768 : direction == Back ? 32767 : 0);
        } else {
            constexpr SDL_Scancode keys[]{SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A};
            if (moving) key(keys[moving], false);
            if (direction) key(keys[direction], true);
        }
        moving = direction;
    }
    void center(bool down) {
        if (pad) SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(pad), SDL_GAMEPAD_BUTTON_RIGHT_STICK, down);
        else key(SDL_SCANCODE_END, down);
    }
    void look(int right, int up) {
        if (pad) {
            axis(SDL_GAMEPAD_AXIS_RIGHTX, right ? std::clamp(right * 8, -16000, 16000) + (right < 0 ? -9000 : 9000) : 0);
            axis(SDL_GAMEPAD_AXIS_RIGHTY, up ? std::clamp(-up * 8, -16000, 16000) + (up < 0 ? 9000 : -9000) : 0);
        } else if (right || up) {
            SDL_Event ev{};
            ev.type = SDL_EVENT_MOUSE_MOTION;
            ev.motion.xrel = static_cast<float>(std::clamp(right / 12, -60, 60) + (right > 0) - (right < 0));
            ev.motion.yrel = static_cast<float>(-std::clamp(up / 40, -30, 30) - (up > 0) + (up < 0));
            send(ev);
        }
    }
    // Close the loop on the guest's own rotation. Send mouse input every few
    // frames so that the 30 Hz mode sees the result of the previous correction.
    // Hold the stick instead, as it turns the view per unit of game time.
    bool aim(int heading, int elevation, int tolerance) {
        const int turn = static_cast<std::int16_t>(heading - yaw), rise = elevation - pitch;
        const bool done = std::abs(turn) < 400 && std::abs(rise) < tolerance;
        const bool now = !done && (pad || waited % 4 == 0);
        look(now && std::abs(turn) >= 400 ? turn : 0, now && std::abs(rise) >= tolerance ? rise : 0);
        return done;
    }
    void console(const std::string& text) {
        for (unsigned i = 0; i <= text.size(); ++i) m->write8(0x8c20cd60 + i, static_cast<std::uint8_t>(text.c_str()[i]));
        key(SDL_SCANCODE_1, true);
        key(SDL_SCANCODE_1, false);
    }
    void next(unsigned to) {
        std::printf("Slope Look: step %u ok, pitch %d (%d to %d), xyz %.0f,%.0f,%.0f\n",
                    step, pitch, lowest, highest, at(0), at(4), at(8));
        step = to;
        waited = 0;
    }
    void finish() {
        complete = true;
        if (auto& quit = dream::host::host_controls().quit) quit();
    }

public:
    const char* name() const override { return "UT Slope Look test"; }
    void on_start(dream::System& sys) override {
        check(!SDL_HasGamepad(), "requires all ports free");
        const char* mode = std::getenv("UTDC_SLOPE_TEST");
        const std::string_view text = mode ? mode : "";
        check(text == "off" || text == "on" || text == "pad", "set UTDC_SLOPE_TEST to off, on or pad");
        levelled = text != "off";
        m = &sys.memory;
        if (text != "pad") return;
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "UT Slope Look test";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        id = SDL_AttachVirtualJoystick(&desc);
        pad = SDL_OpenGamepad(id);
        check(pad, "virtual gamepad");
        fire(false);
        axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
    }
    void on_stop(dream::System&, const char*) override {
        if (pad) {
            SDL_CloseGamepad(pad);
            SDL_DetachVirtualJoystick(id);
        }
        check(complete, "stopped early");
        std::printf("Slope Look: %s passed at %s\n", std::getenv("UTDC_SLOPE_TEST"), utdc::currentSettings.fps.c_str());
    }
    void on_vblank(dream::System& sys) override {
        const auto frame = sys.spg.frames();
        // The first fresh press selects the pad, as in the Auto Aim fixture.
        if (pad) {
            SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(pad), SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                                         frame >= 120 && frame < 127);
            SDL_UpdateJoysticks();
        }
        if (complete || !match_locked() || frame < 1900) return;
        if (!client) {
            first = find_viewport(*m);
            client = first ? m->read32(first + 24) : 0;
        }
        check(valid(client) && method() == (pad ? Device::Gamepad : Device::Keyboard), "input route");
        // Every map gets a new viewport and pawn. Follow UClient::Viewports.
        const auto list = m->read32(client + 44);
        view = valid(list) && m->read32(client + 48) == 1 ? m->read32(list) : 0;
        pawn = valid(view) ? m->read32(view + 48) : 0;
        if (!valid(pawn) || m->read32(pawn + 0x458) != view) {
            check(step >= 8 || step == 0, "lost the player");
            return;
        }
        pitch = angle(0x2d0);
        yaw = angle(0x2d4);
        health = static_cast<int>(m->read32(pawn + 0x31c));
        const bool alive = health > 0 && valid(m->read32(pawn + 0x2c4));
        const bool snap = m->read32(pawn + 0x51c) & 4;
        const auto now = waited++;
        check(now < 2400, "timeout");
        switch (step) {
        case 0:  // Join, then check the flag behind the whole behaviour.
            if (!pad) activeBindings.slope_look = levelled;
            if (now % 120 == 0 || now % 120 == 10) fire(now % 120 == 0);
            if (!alive || now % 120 < 60) break;
            check(snap == levelled, "bSnapToLevel after joining");
            next(round ? 6 : 1);
            break;
        case 1:  // Around the foot of the stairs, facing +X all the way.
            if (!moving) move(Forward);
            if (moving == Forward && at(0) > -480) move(Left);
            if (moving == Left && at(4) < -560) move(Back);
            if (moving != Back || at(0) > -690) break;
            move(Stop);
            next(2);
            break;
        case 2:
            if (!aim(16384, 2500, 300)) break;
            aimed = lowest = highest = pitch;
            next(3);
            break;
        case 3:  // Up the stairs, across the landing and down the other side.
            move(now > 20 ? Forward : Stop);
            lowest = std::min(lowest, pitch);
            highest = std::max(highest, pitch);
            if (at(4) < 480) break;
            move(Stop);
            if (levelled) check(highest > 2000 && lowest < -2000, "stairs did not tilt the view");
            else check(highest == aimed && lowest == aimed, "the ground moved the mouse aim");
            next(4);
            break;
        case 4:
            if (now < 40 || !aim(yaw, 7000, 600)) break;
            aimed = pitch;
            next(5);
            break;
        case 5:  // One tap has to finish, also while the mouse keeps moving.
            if (now == 20) aimed = pitch;
            if (now == 20 || now == 22) center(now == 20);
            if (now > 20 && now < 28 && !pad) look(0, 3);
            if (now > 20) {
                check(pitch <= aimed + 80, "Center View overshot");
                aimed = pitch;
            }
            // Without Slope Look this takes 0.25 s. With it the game eases at
            // the slower rate it uses for slopes.
            check(pitch == 0 || now < 620, "Center View did not level the view");
            if (pitch != 0) level = now + 1;
            if (now < 80 || now < level + 60) break;
            std::printf("Slope Look: level %u VBlanks after Center View\n", level - 20);
            if (pad) return finish();
            next(6);
            break;
        case 6:  // The mouse keeps control afterwards. Walk a few steps with it.
            if (now < 200) {
                if (aim(yaw, 2500, 300)) waited = 200;
                break;
            }
            if (now == 210) aimed = pitch;
            // Unlocked mode raises several VBlanks per 1/60 s of game time.
            walk = 220 + (utdc::currentSettings.fps == "unlocked" ? 600 : 80);
            move(now >= 220 && now < walk ? Forward : Stop);
            if (now < walk + 30) break;
            check(snap == levelled, "bSnapToLevel changed");
            check(levelled ? pitch == 0 : pitch == aimed, levelled ? "flat ground did not level the view" :
                                                                     "walking moved the mouse aim");
            if (round == 2) return finish();
            next(round ? 8 : 7);
            break;
        case 7:
            if (!now) console("SUICIDE");
            if (now < 200) break;
            check(health <= 0 || alive, "suicide");
            round = 1;
            next(0);
            break;
        case 8:  // The new map has its own viewport and pawn.
            if (!now) console("open dm-deck16-dc?numbots=0");
            if (view == first) break;
            round = 2;
            next(0);
            break;
        }
    }
};
SlopeLookTest test;
dream::host::Register registration(test);
}
