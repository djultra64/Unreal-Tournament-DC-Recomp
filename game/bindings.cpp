#include "bindings.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <istream>
#include <ostream>
#include <span>
#include <sstream>

namespace utdc::controls {
namespace {
static_assert(mouse_code(0) == SDL_SCANCODE_COUNT);
constexpr int mouse(int button) { return mouse_code(button); }
constexpr int wheel_up = wheel_up_code, wheel_down = wheel_down_code;
constexpr int lt = trigger_left, rt = trigger_right;
constexpr std::array labels{"Primary Fire", "Alt Fire", "Prev Weapon", "Next Weapon",
                            "Jump", "Crouch", "Target Lock", "Scores", "Pause", "Center View",
                            "Move Forward", "Move Back", "Strafe Left", "Strafe Right",
                            // Same groups and names as the console's keyboard page.
                            "Hammer/Translocator", "Enforcer", "Bio Rifle", "Shock Rifle",
                            "Pulse Gun", "Ripper", "Minigun", "Flak Cannon", "Rocket Launcher",
                            "Sniper Rifle/Redeemer"};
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
           SDL_SCANCODE_ESCAPE, SDL_SCANCODE_END, SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
           SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5,
           SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0},
      pad{rt, lt, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
          SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
          SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_RIGHT_STICK} {}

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
        case unbound: return "-";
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
    case unbound: return "-";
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

int weapon_slot(const Bindings& bindings, int code) {
    const auto first = bindings.keys.begin() + static_cast<int>(Action::Weapon1);
    const auto found = std::find(first, bindings.keys.end(), code);
    return code == unbound || found == bindings.keys.end() ? 0 : static_cast<int>(found - first) + 1;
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
        bindings.rumble = defaults.rumble;
    } else {
        bindings.keys = defaults.keys;
        bindings.mouse_y = defaults.mouse_y;
        bindings.mouse_sensitivity = defaults.mouse_sensitivity;
        bindings.slope_look = defaults.slope_look;
    }
}

// Persist SDL scancodes and standardized gamepad button IDs. Keep the native
// Dreamcast bindings file intact, including when a profile can't be read.
// v0.5 reads the first 13 keys and 9 buttons by position and ignores the rest.
// Later rows follow on named lines, so either version accepts the other's file.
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
    const Bindings defaults;
    candidate.keys.fill(unbound);
    candidate.pad.fill(unbound);
    const auto used = [](const auto& codes, int x) {
        return x != unbound && std::find(codes.begin(), codes.end(), x) != codes.end();
    };
    const auto read = [&](std::istream& in, Device device, auto& codes, Action first, Action last) {
        for (auto i = static_cast<int>(first); i < static_cast<int>(last); ++i) {
            int x;
            if (!(in >> x) || (x != unbound && !valid(device, x)) || used(codes, x)) return false;
            codes[i] = x;
        }
        return true;
    };
    if (!read(stream, Device::Keyboard, candidate.keys, Action::Primary, Action::Center) ||
        !read(stream, Device::Keyboard, candidate.keys, Action::Forward, Action::Weapon1) ||
        !read(stream, Device::Gamepad, candidate.pad, Action::Primary, Action::Center))
        return false;
    bool weapons = false, center = false, slope = false, gaps = false, rumble = false;
    for (std::string line; std::getline(stream, line);) {
        std::istringstream row(line);
        std::string name;
        row >> name;
        if (name == "weapons") {
            if (weapons || !read(row, Device::Keyboard, candidate.keys, Action::Weapon1, Action::Count)) return false;
            weapons = true;
        } else if (name == "center") {
            if (center || !read(row, Device::Keyboard, candidate.keys, Action::Center, Action::Forward) ||
                !read(row, Device::Gamepad, candidate.pad, Action::Center, Action::Forward)) return false;
            center = true;
        } else if (name == "slope") {
            if (slope || !(row >> candidate.slope_look)) return false;
            slope = true;
        } else if (name == "rumble") {
            if (rumble || !(row >> candidate.rumble) ||
                candidate.rumble < 0 || candidate.rumble > 100) return false;
            rumble = true;
        } else if (name == "unbound") {
            unsigned keys, pad;
            constexpr auto center_bit = 1u << static_cast<int>(Action::Center);
            if (gaps || !(row >> keys >> pad) || keys >= (1u << static_cast<int>(Action::Weapon1)) ||
                (keys & center_bit) || pad >= center_bit) return false;
            gaps = true;
            for (unsigned i = 0; i < candidate.keys.size(); ++i)
                if (keys & (1u << i)) candidate.keys[i] = unbound;
            for (unsigned i = 0; i < candidate.pad.size(); ++i)
                if (pad & (1u << i)) candidate.pad[i] = unbound;
        } else continue; // Ignore unknown rows from newer builds.
        if (row >> name) return false;
    }
    // A default for a new row never takes a key the player already assigned.
    const auto add = [&](auto& codes, const auto& initial, Action first, Action last) {
        for (auto i = static_cast<int>(first); i < static_cast<int>(last); ++i)
            if (!used(codes, initial[i])) codes[i] = initial[i];
    };
    if (!weapons) add(candidate.keys, defaults.keys, Action::Weapon1, Action::Count);
    if (!center) {
        add(candidate.keys, defaults.keys, Action::Center, Action::Forward);
        add(candidate.pad, defaults.pad, Action::Center, Action::Forward);
    }
    bindings = candidate;
    return true;
}

void write_profile(std::ostream& stream, const Bindings& b) {
    // An empty row can take a key from a v0.5 action. That reader rejects
    // the entire file on -1, so give it a free default and mark the gap for us.
    const Bindings defaults;
    auto legacy = b;
    const auto fill = [](auto& codes, const auto& initial, Action end) {
        unsigned mask = 0;
        const auto free = [&](int code) { return std::find(codes.begin(), codes.end(), code) == codes.end(); };
        for (int i = 0; i < static_cast<int>(end); ++i) {
            if (i == static_cast<int>(Action::Center) || codes[i] != unbound) continue;
            mask |= 1u << i;
            // There are as many distinct defaults as rows, and at least one gap.
            codes[i] = free(initial[i]) ? initial[i] : *std::find_if(initial.begin(), initial.end(), free);
        }
        return mask;
    };
    const auto keys = fill(legacy.keys, defaults.keys, Action::Weapon1);
    const auto pad = fill(legacy.pad, defaults.pad, Action::Center);
    const auto write = [&](std::span<const int> codes, Action first, Action last) {
        for (auto i = static_cast<int>(first); i < static_cast<int>(last); ++i) stream << codes[i] << ' ';
    };
    stream << "2 " << b.right_move << ' ' << b.mouse_sensitivity << ' ' << b.stick_sensitivity << ' ' << b.mouse_y << ' ' << b.deadzone << '\n';
    write(legacy.keys, Action::Primary, Action::Center);
    write(legacy.keys, Action::Forward, Action::Weapon1);
    stream << '\n';
    write(legacy.pad, Action::Primary, Action::Center);
    if (keys || pad) stream << "\nunbound " << keys << ' ' << pad;
    stream << "\nweapons ";
    write(b.keys, Action::Weapon1, Action::Count);
    stream << "\ncenter ";
    write(b.keys, Action::Center, Action::Forward);
    write(b.pad, Action::Center, Action::Forward);
    stream << "\nslope " << b.slope_look << '\n';
    stream << "rumble " << b.rumble << '\n';
}
} // namespace utdc::controls
