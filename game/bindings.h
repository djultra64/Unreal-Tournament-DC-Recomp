#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <iosfwd>

namespace utdc::controls {

enum class Device { Keyboard, Gamepad };
enum class Action { Primary, Secondary, Previous, Next, Jump, Crouch, Lock, Scores,
                    Pause, Center, Forward, Backward, Left, Right,
                    // Keyboard rows only. Pads use the prefix up to Center.
                    Weapon1, Weapon10 = Weapon1 + 9, Count };

constexpr int action_count(Device device) {
    return static_cast<int>(device == Device::Gamepad ? Action::Forward : Action::Count);
}

constexpr int unbound = -1;
constexpr int trigger_left = 100, trigger_right = 101;
constexpr int mouse_code(int button) { return 512 + button; }
constexpr int wheel_up_code = mouse_code(33), wheel_down_code = mouse_code(34);

struct Bindings {
    // SDL scancodes and mouse buttons or gamepad buttons and triggers.
    // Use bind_event() to modify a row without creating duplicates.
    std::array<int, action_count(Device::Keyboard)> keys{};
    std::array<int, action_count(Device::Gamepad)> pad{};
    bool right_move = false;
    int mouse_y = 1; // 1 normal, -1 inverted
    bool slope_look = false; // keyboard and mouse only, pads use the game's own switch
    int deadzone = 20; // radial percentage
    int mouse_sensitivity = 100;  // percent, 10..300
    int stick_sensitivity = 100;  // percent, 10..300
    int rumble = 100;  // shared controller strength, 0..100

    Bindings();
};

extern Bindings activeBindings;
const char* action_label(Action action);
std::string binding_label(const Bindings& bindings, Device device, Action action);
bool bind_event(Bindings& bindings, Device device, Action action, const void* sdl_event);
void reset_bindings(Bindings& bindings, Device device);
void save_bindings(const Bindings& bindings);
bool read_profile(std::istream& stream, Bindings& bindings);
void write_profile(std::ostream& stream, const Bindings& bindings);
int input_code(Device device, const void* sdl_event);
// 1 to 10 for a key or button that selects a weapon group, otherwise 0.
int weapon_slot(const Bindings& bindings, int code);
Device method();
bool match_locked();
bool allow_event(const void* sdl_event);
void note_event(const void* sdl_event);
void custom_page(bool open);

} // namespace utdc::controls
