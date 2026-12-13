#include "bindings.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <istream>
#include <ostream>

namespace utdc::controls {
namespace {
static_assert(mouse_code(0) == SDL_SCANCODE_COUNT);
constexpr int mouse(int button) { return mouse_code(button); }
constexpr int wheel_up = wheel_up_code, wheel_down = wheel_down_code;
constexpr int lt = trigger_left, rt = trigger_right;
constexpr std::array labels{"Primary Fire", "Alt Fire", "Prev Weapon", "Next Weapon",
                            "Jump", "Crouch", "Target Lock", "Scores", "Pause",
                            "Move Forward", "Move Back", "Strafe Left", "Strafe Right"};
static_assert(labels.size() == static_cast<int>(Action::Count));

bool valid(Device device, int code) {
    if (device == Device::Gamepad)
        return code == rt || code == lt ||
               (code >= 0 && code < SDL_GAMEPAD_BUTTON_COUNT && code != SDL_GAMEPAD_BUTTON_GUIDE);
    return (code > SDL_SCANCODE_UNKNOWN && code < SDL_SCANCODE_COUNT &&
            code != SDL_SCANCODE_F10 && code != SDL_SCANCODE_F11 && code != SDL_SCANCODE_F12 &&
            *SDL_GetScancodeName(static_cast<SDL_Scancode>(code))) ||
           (code >= mouse(1) && code <= mouse(32)) || code == wheel_up || code == wheel_down;
}

std::string uppercase(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return s;
}
} // namespace

Bindings::Bindings()
    : keys{mouse(SDL_BUTTON_LEFT), mouse(SDL_BUTTON_RIGHT), wheel_up, wheel_down,
           SDL_SCANCODE_SPACE, SDL_SCANCODE_C, SDL_SCANCODE_E, SDL_SCANCODE_TAB,
           SDL_SCANCODE_ESCAPE, SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D},
      pad{rt, lt, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
          SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
          SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_START} {}

Bindings activeBindings;

const char* action_label(Action action) {
    const auto i = static_cast<unsigned>(action);
    return i < labels.size() ? labels[i] : "";
}

std::string binding_label(const Bindings& bindings, Device device, Action action) {
    const auto i = static_cast<int>(action);
    if (i < 0 || i >= action_count(device)) return {};
    if (device == Device::Gamepad) {
        const int code = bindings.pad[i];
        switch (code) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return "A";
        case SDL_GAMEPAD_BUTTON_EAST: return "B";
        case SDL_GAMEPAD_BUTTON_WEST: return "X";
        case SDL_GAMEPAD_BUTTON_NORTH: return "Y";
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB";
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB";
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return "PAD UP";
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "PAD DOWN";
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "PAD LEFT";
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "PAD RIGHT";
        case rt: return "RT";
        case lt: return "LT";
        default:
            if (const char* name = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(code)))
                return uppercase(name);
            return {};
        }
    }
    const int code = bindings.keys[i];
    switch (code) {
    case wheel_up: return "WHEEL UP";
    case wheel_down: return "WHEEL DOWN";
    case mouse(SDL_BUTTON_LEFT): return "MOUSE 1";
    case mouse(SDL_BUTTON_RIGHT): return "MOUSE 2";
    case mouse(SDL_BUTTON_MIDDLE): return "MOUSE 3";
    case SDL_SCANCODE_LCTRL: return "L CTRL";
    case SDL_SCANCODE_RCTRL: return "R CTRL";
    case SDL_SCANCODE_LSHIFT: return "L SHIFT";
    case SDL_SCANCODE_RSHIFT: return "R SHIFT";
    case SDL_SCANCODE_ESCAPE: return "ESC";
    default:
        if (code > SDL_SCANCODE_COUNT) return "MOUSE " + std::to_string(code - SDL_SCANCODE_COUNT);
        return uppercase(SDL_GetScancodeName(static_cast<SDL_Scancode>(code)));
    }
}

int input_code(Device device, const void* sdl_event) {
    const auto& e = *static_cast<const SDL_Event*>(sdl_event);
    int code = -1;
    if (device == Device::Gamepad) {
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
            code = e.gbutton.button;
        if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.value > 18000) {
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) code = lt;
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) code = rt;
        }
    } else {
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
            code = e.key.scancode;
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
            code = mouse(e.button.button);
        if (e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.y != 0)
            code = (e.wheel.y > 0) != (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                 ? wheel_up : wheel_down;
    }
    return valid(device, code) ? code : -1;
}

bool bind_event(Bindings& bindings, Device device, Action action, const void* sdl_event) {
    const int code = input_code(device, sdl_event);
    const auto i = static_cast<int>(action);
    if (code == -1 || i < 0 || i >= action_count(device)) return false;
    const auto replace = [i, code](auto& bindings_for_device) {
        auto other = std::find(bindings_for_device.begin(), bindings_for_device.end(), code);
        if (other != bindings_for_device.end()) *other = bindings_for_device[i];
        bindings_for_device[i] = code;
    };
    if (device == Device::Gamepad) replace(bindings.pad);
    else replace(bindings.keys);
    return true;
}

void reset_bindings(Bindings& bindings, Device device) {
    const Bindings defaults;
    if (device == Device::Gamepad) {
        bindings.pad = defaults.pad;
        bindings.right_move = defaults.right_move;
        bindings.deadzone = defaults.deadzone;
        bindings.stick_sensitivity = defaults.stick_sensitivity;
    } else {
        bindings.keys = defaults.keys;
        bindings.mouse_y = defaults.mouse_y;
        bindings.mouse_sensitivity = defaults.mouse_sensitivity;
    }
}

// Persist SDL scancodes and standardized gamepad button IDs. Keep the native
// Dreamcast bindings file intact, including when a profile can't be read.
bool read_profile(std::istream& stream, Bindings& bindings) {
    int version = 0;
    Bindings candidate;
    if (!(stream >> version >> candidate.right_move >> candidate.mouse_sensitivity >>
          candidate.stick_sensitivity) || (version != 1 && version != 2) ||
        candidate.mouse_sensitivity < 10 || candidate.mouse_sensitivity > 300 ||
        candidate.stick_sensitivity < 10 || candidate.stick_sensitivity > 300)
        return false;
    if (version == 2 && (!(stream >> candidate.mouse_y >> candidate.deadzone) ||
        (candidate.mouse_y != 1 && candidate.mouse_y != -1) ||
        candidate.deadzone < 0 || candidate.deadzone > 50)) return false;
    auto read = [&](Device device, auto& codes) {
        for (auto i = codes.begin(); i != codes.end(); ++i) {
            int x;
            if (!(stream >> x) || !valid(device, x) || std::find(codes.begin(), i, x) != i)
                return false;
            *i = x;
        }
        return true;
    };
    if (!read(Device::Keyboard, candidate.keys) || !read(Device::Gamepad, candidate.pad))
        return false;
    bindings = candidate;
    return true;
}

void write_profile(std::ostream& stream, const Bindings& b) {
    stream << "2 " << b.right_move << ' ' << b.mouse_sensitivity << ' ' << b.stick_sensitivity << ' ' << b.mouse_y << ' ' << b.deadzone << '\n';
    for (int key : b.keys) stream << key << ' ';
    stream << '\n';
    for (int button : b.pad) stream << button << ' ';
    stream << '\n';
}
} // namespace utdc::controls
