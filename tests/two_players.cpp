// Integration fixture only. Run the NTSC-U practice menu from cold boot
// without a VMU. See README.md for the timeline and build instructions.
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
class LocalMatch : public dream::host::Extension {
    std::array<SDL_Gamepad*, 2> pads{};
    std::array<SDL_JoystickID, 2> ids{};

public:
    const char* name() const override { return "UT two-player integration test"; }

    void on_start(dream::System&) override {
        int connected = 0;
        SDL_free(SDL_GetGamepads(&connected));
        if (connected) {
            std::fprintf(stderr, "The two-player test requires both ports free.\n");
            std::exit(2);
        }
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.name = "UT split test";
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        for (unsigned i = 0; i < pads.size(); ++i) {
            ids[i] = SDL_AttachVirtualJoystick(&desc);
            pads[i] = SDL_OpenGamepad(ids[i]);
            if (!pads[i]) {
                std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
                std::exit(2);
            }
        }
    }

    void on_vblank(dream::System& sys) override {
        const auto frame = sys.spg.frames();
        const auto active = [frame](unsigned start, unsigned duration = 9) {
            return frame >= start && frame < start + duration;
        };
        for (unsigned i = 0; i < pads.size(); ++i) {
            auto* stick = SDL_GetGamepadJoystick(pads[i]);
            const bool first = i == 0;
            const bool accept = first
                ? active(650) || active(810) || active(890) || active(970) || active(1050) ||
                  active(1130) || active(1210) || active(1550) || active(2750)
                : active(1300) || active(1380);
            SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_START,
                                         first && (active(300) || active(550) || active(2600)));
            SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_SOUTH, accept);
            SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_DPAD_DOWN, first && active(730));
            SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_DPAD_UP, first && active(1470));
            SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
                                       active(2310, 35) ? 32767 : -32768);
            const bool turn = active(2360, 45) || active(2940, 65);
            SDL_SetJoystickVirtualAxis(stick, first ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_RIGHTY,
                                       turn ? (first ? 16000 : 15000) : 0);
            SDL_SetJoystickVirtualAxis(stick, first ? SDL_GAMEPAD_AXIS_LEFTY : SDL_GAMEPAD_AXIS_LEFTX,
                                       active(2850, 80) ? (first ? -24000 : 23000) : 0);
        }
        SDL_UpdateJoysticks();
    }

    void on_stop(dream::System&, const char*) override {
        for (unsigned i = 0; i < pads.size(); ++i) {
            SDL_CloseGamepad(pads[i]);
            SDL_DetachVirtualJoystick(ids[i]);
        }
    }
};

LocalMatch match;
dream::host::Register registration(match);
}
