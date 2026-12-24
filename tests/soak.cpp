// Isolated soak test, fresh VMU, --quick --rtc-seed 1. Run it through
// tools/test_soak.py. Practice opens each URL of UTDC_SOAK_URLS in turn and a
// random virtual gamepad (UTDC_SOAK_SEED) plays it. A match must not miss a
// single call target: one missed jump in a renderer loop nests on the host
// stack until the process dies, minutes later and first on Windows.
#include "controls.h"
#include "native_menu.h"
#include "dream/runtime/host_ext.h"

#include <SDL3/SDL.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {
// Format string of the Deathmatch URL in the NTSC-U practiceStart action. The
// game type names behind it are only compared when the type is another one.
constexpr std::uint32_t urlFormat = 0x8c20e428u;
constexpr unsigned urlRoom = 0x8c20e4d8u - urlFormat;

void check(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "UT soak test failed: %s\n", what);
    std::exit(2);
}

class Soak final : public dream::host::Extension {
    std::vector<std::string> urls;
    std::minstd_rand random;
    SDL_JoystickID id{};
    SDL_Gamepad* pad = nullptr;
    std::uint64_t started = 0, menu = 0, misses = 0;
    unsigned matches = 0;

    int pick(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(random); }
    void axis(SDL_GamepadAxis a, int value) {
        SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(pad), a, static_cast<Sint16>(value));
    }
    void button(SDL_GamepadButton b, bool down) {
        SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(pad), b, down);
    }

    void release() {
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a)
            axis(static_cast<SDL_GamepadAxis>(a), a < SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 0 : -32768);
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) button(static_cast<SDL_GamepadButton>(b), false);
    }

    void play(std::uint64_t f) {
        if (f % 24 == 0) {
            axis(SDL_GAMEPAD_AXIS_LEFTX, pick(0, 2) ? pick(-32768, 32767) : 0);
            axis(SDL_GAMEPAD_AXIS_LEFTY, pick(0, 4) ? -32768 : 32767);
            axis(SDL_GAMEPAD_AXIS_RIGHTX, pick(0, 1) ? pick(-24000, 24000) : 0);
            axis(SDL_GAMEPAD_AXIS_RIGHTY, pick(0, 3) ? 0 : pick(-9000, 9000));
            axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, pick(0, 2) ? 32767 : -32768);
            axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, pick(0, 5) ? -32768 : 32767);
            button(SDL_GAMEPAD_BUTTON_SOUTH, !pick(0, 4));
            button(SDL_GAMEPAD_BUTTON_EAST, !pick(0, 15));
            button(SDL_GAMEPAD_BUTTON_NORTH, !pick(0, 20));
            button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, !pick(0, 8));
        } else if (f % 24 == 12) {
            for (auto b : {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER})
                button(b, false);
            // Releasing the trigger is what respawns and starts the match.
            axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
        }
    }

    void set_url(dream::System& sys) {
        const auto& url = urls[matches % urls.size()];
        for (unsigned i = 0; i <= url.size(); ++i)
            sys.memory.write8(urlFormat + i, static_cast<std::uint8_t>(url.c_str()[i]));
    }

public:
    const char* name() const override { return "UT soak test"; }

    void on_start(dream::System& sys) override {
        const char* list = std::getenv("UTDC_SOAK_URLS");
        const char* seed = std::getenv("UTDC_SOAK_SEED");
        random.seed(seed ? static_cast<unsigned>(std::atoi(seed)) : 1);
        std::istringstream in(list ? list : "dm-Curse-dc?numbots=7?dif=7?sl=15?tl=0");
        for (std::string url; in >> url;) {
            check(url.size() < urlRoom && url.find('%') == url.npos, "UTDC_SOAK_URLS");
            urls.push_back(url);
        }
        check(!urls.empty(), "UTDC_SOAK_URLS");
        check(sys.memory.read32(urlFormat) == 0x642d7325u, "URL format string");  // "%s-d"
        set_url(sys);
        // Several soaks run side by side and only one window can have the focus.
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        check(!SDL_HasGamepad(), "requires all gamepad ports free");
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "UT soak test";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        id = SDL_AttachVirtualJoystick(&desc);
        pad = SDL_OpenGamepad(id);
        check(pad, "virtual gamepad");
        release();
    }

    void on_vblank(dream::System& sys) override {
        const auto f = sys.spg.frames();
        const auto screen = utdc::native::current(sys.memory);
        if (!started && utdc::controls::match_locked()) {
            started = f;
            menu = 0;
            release();
            std::printf("Soak: frame %llu, match %u, %s\n", static_cast<unsigned long long>(f), matches + 1,
                        urls[matches % urls.size()].c_str());
            std::fflush(stdout);
        } else if (started && f - started > 500 && screen.name == utdc::native::mainMenu && screen.selected) {
            started = 0;
            menu = f;
            ++matches;
            set_url(sys);
            release();
            std::printf("Soak: frame %llu, match over\n", static_cast<unsigned long long>(f));
        }
        if (started) {
            // The menus and loading may use the fallback, play may not. The port
            // also ignores the pad until it has seen it at rest in the match.
            const auto t = f - started;
            if (t == 500) misses = sys.untranslated.total();
            if (t > 500) play(f);
            if (t > 500 && f % 60 == 0 && utdc::controls::match_locked())
                check(sys.untranslated.total() == misses, "missed call targets during a match");
        } else if (menu) {
            // Accept the six pages of Practice, then Up to Play and Accept.
            const auto t = f - menu, step = t / 90;
            const bool held = t % 90 < 8;
            button(SDL_GAMEPAD_BUTTON_SOUTH, held && step >= 1 && step <= 8 && step != 7);
            button(SDL_GAMEPAD_BUTTON_DPAD_UP, held && step == 7);
            check(t < 3000, "no new match from the menu");
        } else {
            check(f < 3000, "no match from quick start");
        }
        SDL_UpdateJoysticks();
    }

    void on_stop(dream::System&, const char*) override {
        if (pad) SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
        std::printf("Soak: %u matches over\n", matches);
    }
};

Soak test;
dream::host::Register registration(test);
}  // namespace
