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

namespace {
// The profile an unmodified v0.5 build writes, with its 13 keys and 9 buttons.
constexpr const char* old_profile =
    "2 1 150 80 -1 32\n513 515 545 546 44 6 8 43 41 26 22 4 7 \n101 100 9 10 0 1 2 3 6 \n";

void press(Bindings& b, Action action, SDL_Scancode code) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = code;
    check(bind_event(b, Device::Keyboard, action, &e), "key rejected");
}

Action weapon(int slot) { return static_cast<Action>(static_cast<int>(Action::Weapon1) + slot - 1); }

void weapons() {
    using enum Device;
    Bindings b;
    check(action_count(Keyboard) == 24 && action_count(Gamepad) == 10, "weapon rows are keyboard only");
    const char* keys[]{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int slot = 1; slot <= 10; ++slot)
        check(binding_label(b, Keyboard, weapon(slot)) == keys[slot - 1] &&
              weapon_slot(b, b.keys[static_cast<int>(weapon(slot))]) == slot, "default weapon keys");
    check(!weapon_slot(b, SDL_SCANCODE_W) && !weapon_slot(b, unbound) &&
          binding_label(b, Gamepad, Action::Weapon1).empty(), "other codes selected a weapon");

    // Swap with a weapon row, a movement row and a wheel step.
    press(b, weapon(1), SDL_SCANCODE_5);
    check(weapon_slot(b, SDL_SCANCODE_5) == 1 && weapon_slot(b, SDL_SCANCODE_1) == 5, "weapon rows swap");
    press(b, weapon(2), SDL_SCANCODE_W);
    check(weapon_slot(b, SDL_SCANCODE_W) == 2 && binding_label(b, Keyboard, Action::Forward) == "2",
          "weapon and movement rows swap");
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = 1;
    check(bind_event(b, Keyboard, weapon(3), &wheel) && weapon_slot(b, wheel_up_code) == 3 &&
          binding_label(b, Keyboard, Action::Previous) == "3", "wheel selects a weapon");
    std::stringstream profile;
    write_profile(profile, b);
    Bindings saved;
    check(read_profile(profile, saved) && saved.keys == b.keys && saved.pad == b.pad, "weapon roundtrip");
}

void migration() {
    using enum Device;
    Bindings b;
    std::istringstream old(old_profile);
    check(read_profile(old, b) && b.right_move && b.mouse_sensitivity == 150 && b.mouse_y == -1 &&
          binding_label(b, Keyboard, Action::Secondary) == "MOUSE 2", "v0.5 profile");
    for (int slot = 1; slot <= 10; ++slot)
        check(b.keys[static_cast<int>(weapon(slot))] == SDL_SCANCODE_1 + slot - 1, "new defaults");

    // 1 already jumps and 0 opens the scoreboard. Both stay where they are.
    std::istringstream taken("2 0 100 100 1 20\n513 515 545 546 30 6 8 39 41 26 22 4 7 \n"
                             "101 100 9 10 0 1 2 3 6 \n");
    check(read_profile(taken, b) && binding_label(b, Keyboard, Action::Jump) == "1" &&
          binding_label(b, Keyboard, Action::Scores) == "0" &&
          binding_label(b, Keyboard, weapon(1)) == "-" && binding_label(b, Keyboard, weapon(10)) == "-" &&
          weapon_slot(b, SDL_SCANCODE_1) == 0 && weapon_slot(b, SDL_SCANCODE_2) == 2, "player bindings win");
    std::stringstream profile;
    write_profile(profile, b);
    Bindings saved;
    check(read_profile(profile, saved) && saved.keys == b.keys, "unbound roundtrip");
    // An unbound row has no key to give in exchange.
    press(b, weapon(1), SDL_SCANCODE_1);
    check(weapon_slot(b, SDL_SCANCODE_1) == 1 && binding_label(b, Keyboard, Action::Jump) == "-",
          "take a key for an unbound row");
    // v0.5 rejects the whole profile if a swap leaves even one -1 in its rows.
    press(b, weapon(10), SDL_SCANCODE_SPACE);
    b.pad[static_cast<int>(Action::Center)] = unbound;
    SDL_Event button{};
    button.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    button.gbutton.button = SDL_GAMEPAD_BUTTON_WEST;
    check(bind_event(b, Gamepad, Action::Center, &button), "take a button for an unbound row");
    std::stringstream swapped;
    write_profile(swapped, b);
    std::istringstream legacy(swapped.str());
    for (int i = 0; i < 3; ++i) {
        std::string line;
        check(std::getline(legacy, line) && line.find("-1") == std::string::npos, "unbound v0.5 row");
    }
    check(read_profile(swapped, saved) && saved.keys == b.keys && saved.pad == b.pad,
          "unbound legacy actions did not roundtrip");

    // v0.5 must still find its 13 unique keys and 9 buttons first.
    std::stringstream fresh;
    write_profile(fresh, Bindings{});
    std::string text = fresh.str();
    check(text.starts_with("2 0 100 100 1 20\n513 515 545 546 44 6 8 43 41 26 22 4 7 \n"
                           "101 100 9 10 0 1 2 3 6 \n"), "layout read by v0.5");
    std::istringstream future(text + "gadget 1 2 3\n");
    check(read_profile(future, saved) && saved.keys == Bindings{}.keys, "unknown later rows");
    std::istringstream duplicate(std::string(old_profile) + "weapons 30 31 32 33 34 35 36 37 38 30\n");
    std::istringstream shared(std::string(old_profile) + "weapons 26 31 32 33 34 35 36 37 38 39\n");
    std::istringstream flag(std::string(old_profile) + "slope 2\n");
    std::istringstream cut(std::string(old_profile) + "weapons 30 31\n");
    std::istringstream suffix(std::string(old_profile) + "slope 1x\n");
    std::istringstream repeated(std::string(old_profile) + "center 77 8\ncenter 13 7\n");
    std::istringstream missing(std::string(old_profile) + "center 77\n8\n");
    check(!read_profile(duplicate, saved) && !read_profile(shared, saved) && !read_profile(cut, saved) &&
          !read_profile(flag, saved) && !read_profile(suffix, saved) && !read_profile(repeated, saved) &&
          !read_profile(missing, saved) && !saved.slope_look && saved.keys == Bindings{}.keys,
          "damaged profile rows accepted");
}

void vibration() {
    Bindings b;
    b.rumble = 0;
    std::istringstream old(old_profile);
    check(read_profile(old, b) && b.rumble == 100, "existing profiles start with vibration enabled");
    for (const auto* bad : {"rumble -1\n", "rumble 101\n", "rumble 7x\n", "rumble 20\nrumble 50\n"}) {
        std::istringstream invalid(std::string(old_profile) + bad);
        check(!read_profile(invalid, b), "invalid rumble strength accepted");
    }
    for (int value : {0, 30, 100}) {
        std::istringstream from(std::string(old_profile) + "rumble " + std::to_string(value) + "\n");
        check(read_profile(from, b) && b.rumble == value, "valid rumble strength rejected");
        reset_bindings(b, Device::Keyboard);
        std::ostringstream out;
        write_profile(out, b);
        std::istringstream saved(out.str());
        Bindings copy;
        check(read_profile(saved, copy) && copy.rumble == value,
              "keyboard reset or profile save lost rumble strength");
        reset_bindings(b, Device::Gamepad);
        check(b.rumble == 100, "controller reset must restore rumble");
    }
}

void view() {
    using enum Device;
    Bindings b;
    check(binding_label(b, Keyboard, Action::Center) == "END" && !b.slope_look, "console Center View key");
    std::istringstream old(old_profile);
    b.slope_look = true;
    check(read_profile(old, b) && binding_label(b, Keyboard, Action::Center) == "END" &&
          binding_label(b, Gamepad, Action::Center) == "R3" && !b.slope_look &&
          binding_label(b, Keyboard, Action::Forward) == "W", "v0.5 profile gains the view rows");

    // End already crouches and R3 already locks a target.
    std::istringstream taken("2 0 100 100 1 20\n513 515 545 546 44 77 8 43 41 26 22 4 7 \n"
                             "101 100 9 10 0 1 8 3 6 \nweapons 30 31 32 33 34 35 36 37 38 39\n");
    check(read_profile(taken, b) && binding_label(b, Keyboard, Action::Center) == "-" &&
          binding_label(b, Keyboard, Action::Crouch) == "END" &&
          binding_label(b, Gamepad, Action::Center) == "-" &&
          binding_label(b, Gamepad, Action::Lock) == "R3", "Center View took an assigned input");
    b.slope_look = true;
    std::stringstream profile;
    write_profile(profile, b);
    Bindings saved;
    check(read_profile(profile, saved) && saved.keys == b.keys && saved.pad == b.pad && saved.slope_look,
          "view roundtrip");

    b = {};
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = SDL_GAMEPAD_BUTTON_NORTH;
    check(bind_event(b, Gamepad, Action::Center, &e) &&
          binding_label(b, Gamepad, Action::Scores) == "R3", "Center View swaps on a pad");
    b.slope_look = true;
    reset_bindings(b, Gamepad);
    check(b.slope_look && b.pad == Bindings{}.pad, "pad reset changed the mouse");
    reset_bindings(b, Keyboard);
    check(!b.slope_look, "keyboard reset");
}
} // namespace

int main() {
    using enum Device;
    vibration();
    view();
    weapons();
    migration();
    Bindings b;
    check(!b.right_move && b.mouse_sensitivity == 100 && b.stick_sensitivity == 100, "defaults");
    const char* labels[]{"RT", "LT", "LB", "RB", "A", "B", "X", "Y", "START", "R3"};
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
