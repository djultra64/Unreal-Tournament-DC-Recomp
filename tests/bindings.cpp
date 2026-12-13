#include "bindings.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <sstream>

using namespace utdc::controls;

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

int main() {
    using enum Device;
    Bindings b;
    check(!b.right_move && b.mouse_sensitivity == 100 && b.stick_sensitivity == 100, "defaults");
    const char* labels[]{"RT", "LT", "LB", "RB", "A", "B", "X", "Y", "START"};
    for (int i = 0; i < action_count(Gamepad); ++i)
        check(binding_label(b, Gamepad, static_cast<Action>(i)) == labels[i], "gamepad layout");
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = SDL_GAMEPAD_BUTTON_WEST;
    check(!bind_event(b, Keyboard, Action::Primary, &e), "wrong input accepted");
    check(bind_event(b, Gamepad, Action::Primary, &e) &&
          binding_label(b, Gamepad, Action::Lock) == "RT" &&
          binding_label(b, Gamepad, Action::Primary) == "X", "duplicate buttons must swap");
    e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    e.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    e.gaxis.value = 4700;
    check(!bind_event(b, Gamepad, Action::Jump, &e), "trigger noise");
    e.gaxis.value = 22000;
    check(bind_event(b, Gamepad, Action::Jump, &e) &&
          binding_label(b, Gamepad, Action::Jump) == "RT", "physical trigger");
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_K;
    e.key.repeat = false;
    check(bind_event(b, Keyboard, Action::Forward, &e) &&
          binding_label(b, Keyboard, Action::Forward) == "K", "keyboard bind");
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_X1;
    check(bind_event(b, Keyboard, Action::Forward, &e), "mouse button");
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.y = -1;
    e.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    check(bind_event(b, Keyboard, Action::Crouch, &e) &&
          binding_label(b, Keyboard, Action::Crouch) == "WHEEL UP", "wheel direction");
    b.right_move = true;
    b.mouse_sensitivity = 180;
    b.stick_sensitivity = 80;
    b.deadzone = 32;
    b.mouse_y = -1;
    std::stringstream profile;
    write_profile(profile, b);
    Bindings saved;
    check(read_profile(profile, saved) && saved.keys == b.keys && saved.pad == b.pad &&
          saved.right_move && saved.deadzone == 32 && saved.mouse_y == -1 && saved.mouse_sensitivity == 180 && saved.stick_sensitivity == 80,
          "binding roundtrip");
    std::istringstream broken("1 0 25 25 255 255 255");
    check(!read_profile(broken, saved) && saved.keys == b.keys && saved.right_move,
          "bad profile replaced active bindings");
    reset_bindings(b, Gamepad);
    check(b.pad == Bindings{}.pad && !b.right_move && b.deadzone == 20 && b.mouse_y == -1 && b.keys == saved.keys,
          "reset gamepad affected keyboard");
    reset_bindings(b, Keyboard);
    check(b.keys == Bindings{}.keys && b.mouse_sensitivity == 100 && b.mouse_y == 1, "reset keyboard");
}
