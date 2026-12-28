#include "options.h"
#include "rumble.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/maple/maple.h"
#include <SDL3/SDL.h>
#include <array>
#include <cstdio>
#include <utility>

namespace utdc {
namespace {
using namespace native;
using controls::Device;
enum class Key { Up, Down, PageUp, PageDown, Left, Right, Select, Apply, Cancel };
template<class T, class U, std::size_t N>
void cycle(T& value, const std::array<U, N>& choices, int direction) {
    const int current = int(std::find(choices.begin(), choices.end(), value) - choices.begin());
    value = choices[(current + direction + int(N)) % int(N)];
}

// The menu interpreter executes our buttons through the same callback
// as other NTSC-U options. Keep its parent running while editing a local
// draft. Rendering goes through the game's display list, never a host panel.
class Options final : public dream::host::Extension {
    std::uint16_t previous = 0;
    bool neutral = false;
    float wheel = 0;
    SettingsAction pending = SettingsAction::None;
    int windowW = 0, windowH = 0;

    void begin(Page page) {
        e.page = page;
        e.settings = currentSettings;
        if (!e.settings.height) e.settings.height = 1080;
        if (auto& get = dream::host::host_controls().fullscreen)
            e.settings.fullscreen = get();
        e.bindings = controls::activeBindings;
        e.first = e.row = 0;
        wheel = 0;
        e.capture = false;
        e.test_hint = nullptr;
        neutral = true;
        int count = 0;
        auto* ids = SDL_GetGamepads(&count);
        for (int i=0; ids && i<count; ++i) {
            if (auto* pad = SDL_GetGamepadFromID(ids[i]))
                for (auto axis : {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY})
                    if (std::abs(SDL_GetGamepadAxis(pad,axis)) >= 9500) neutral = false;
        }
        SDL_free(ids);
        previous = 0;
        controls::custom_page(true);
        std::printf("Options: %s\n", page == Page::Quit ? "Quit game" : page == Page::Pad ? "Controller bindings" :
                    page == Page::Video ? "Video and Game" : "Keyboard and Mouse");
    }

    void adjust(int dir) {
        auto& s = e.settings;
        auto& b = e.bindings;
        if (e.page == Page::Video) {
            switch (e.row) {
                case 0: cycle(s.height, std::array{720,1080,1440,2160}, dir); break;
                case 1: s.wide = !s.wide; break;
                case 2: cycle(s.fps, std::array{"original","60","unlocked"}, dir); break;
                case 3: s.fullscreen = !s.fullscreen; break;
                case 4: s.vsync = !s.vsync; break;
                case 5: cycle(s.bots, std::array{-1,0,1,2,3,4,5,6,7}, dir); break;
                case 6: s.unlock = !s.unlock; break;
                case 7: s.quick = !s.quick; break;
            }
        } else if (e.row == e.actions()) {
            auto& speed = e.page == Page::Pad ? b.stick_sensitivity : b.mouse_sensitivity;
            speed = std::clamp(speed + dir * 5, 10, 300);
        } else if (e.page == Page::Pad) {
            if (e.row == e.actions()+1) b.right_move = !b.right_move;
            if (e.row == e.actions()+2) s.invert = !s.invert;
            if (e.row == e.actions()+3) b.deadzone = std::clamp(b.deadzone + dir, 0, 50);
            if (e.row == e.actions()+4 && !controls::match_locked()) s.dual = !s.dual;
            if (e.strength_row(e.row)) {
                rumble::stop_preview();
                e.test_hint = nullptr;
                b.rumble = std::clamp(b.rumble + dir * 10, 0, 100);
            }
        } else if (e.page == Page::Keys && e.row == e.actions()+1) {
            b.mouse_y = -b.mouse_y;
        } else if (e.page == Page::Keys && e.row == e.actions()+2) {
            b.slope_look = !b.slope_look;
        }
    }

    void key(Key k, rumble::PadId source = 0) {
        if (pending != SettingsAction::None || e.page == Page::None) return;
        if (e.page == Page::Quit) {
            if (k == Key::Select || k == Key::Cancel) {
                pending = SettingsAction::Cancel;
                if (k == Key::Select && e.row == 1)
                    if (auto& quit = dream::host::host_controls().quit) quit();
            } else if (k != Key::Apply && k != Key::PageUp && k != Key::PageDown) e.row ^= 1;
            return;
        }
        const int rows = e.rows();
        if (e.capture) {
            if (k == Key::Cancel) e.capture = false;
            return;
        }
        if (k == Key::Cancel || (k == Key::Select && e.row == rows+1)) {
            pending = SettingsAction::Cancel;
        } else if (k == Key::Apply || (k == Key::Select && e.row == rows)) {
            pending = SettingsAction::Apply;
        } else if (k == Key::Up || k == Key::Down) {
            e.row = (e.row + (k == Key::Up ? -1 : 1) + rows + 2) % (rows+2);
            e.reveal();
        } else if (k == Key::PageUp || k == Key::PageDown) {
            if (rows <= Editor::visible) return;
            // Keep one row in common and stop at either end of the list.
            const int step = k == Key::PageUp ? 1-Editor::visible : Editor::visible-1;
            e.row = std::clamp(std::min(e.row, rows-1) + step, 0, rows-1);
            e.reveal();
        } else if (e.row >= rows) {
            e.row = e.row == rows ? rows+1 : rows;
        } else if (e.row < e.actions()) {
            if (k == Key::Select && e.can_capture()) e.capture = true;
        } else if (e.test_row(e.row)) {
            if (k == Key::Select) {
                e.test_hint = rumble::preview(source, e.bindings.rumble);
                e.test_until = SDL_GetTicks() + 2500;
            }
        } else if (e.page != Page::Video && e.row == rows-1) {
            if (k == Key::Select) {
                controls::reset_bindings(e.bindings,e.device());
                if (e.page == Page::Pad) {
                    rumble::stop_preview();
                    e.test_hint = nullptr;
                    e.settings.invert = false;
                    if (!controls::match_locked()) e.settings.dual = true;
                }
            }
        } else {
            adjust(k == Key::Left ? -1 : 1);
        }
    }

    void pointer(float px, float py, bool press) {
        if (!windowW || !windowH) return;
        const float ratio = currentSettings.wide ? 16.f/9 : 4.f/3;
        const float h = std::min(float(windowH),float(windowW)/ratio);
        const float x = (px - float(windowW)/2)*480/h + 320;
        const float y = (py - float(windowH)/2)*480/h + 240;
        if (x < 54 || x > 586) return;
        if (e.page == Page::Quit) {
            if (y >= 244 && y < 280 && x > 200 && x < 440) {
                e.row = int(x >= 320);
                if (press) key(Key::Select);
            }
            return;
        }
        if (y >= 384 && y < 419) {
            e.row = e.rows() + int(x >= 320);
            if (press) key(Key::Select);
        } else if (y >= float(e.top()) && y < 369) {
            const int index = int(y - float(e.top())) / e.step();
            if (index >= Editor::visible || e.first+index >= e.rows()) return;
            e.row = e.first+index;
            if (press) key(x < 345 && e.row >= e.actions() && !e.test_row(e.row) &&
                           (e.page==Page::Video || e.row < e.rows()-1) ?
                           Key::Left : Key::Select);
        }
    }

public:
    Editor e;
    dream::Memory* memory = nullptr;
    void on_start(dream::System& sys) override { memory = &sys.memory; }
    void on_stop(dream::System&, const char*) override {
        rumble::stop_preview();
        memory = nullptr;
    }
    const char* name() const override { return "UT Options"; }
    bool wants_overlay() override { return true; } // delivery of SDL input only

    void on_vblank(dream::System& sys) override {
        const auto now = current(sys.memory);
        if (now.page != e.screen.page && e.page != Page::None) {
            rumble::stop_preview();
            e.page = Page::None;
            e.capture = false;
            pending = SettingsAction::None;
            controls::custom_page(false);
        }
        if (now != e.screen) connect(sys.memory, now);
        e.screen = now;
        const auto open = std::exchange(requested, Page::None);
        if (open != Page::None && open == destination(now) && e.page == Page::None)
            begin(open);
    }

    SettingsAction poll(Settings& proposed) {
        const auto action = std::exchange(pending, SettingsAction::None);
        if (action == SettingsAction::None) return action;
        rumble::stop_preview();
        if (action == SettingsAction::Apply) {
            proposed = e.settings;
            if (e.page == Page::Pad || e.page == Page::Keys) {
                controls::save_bindings(e.bindings);
            }
        }
        e.page = Page::None;
        controls::custom_page(false);
        return action;
    }

    // Scripted tests supply active-low Maple buttons instead of SDL events.
    void buttons(std::uint16_t mask) {
        using namespace dream::maple;
        const auto down = previous & ~mask;
        previous = mask;
        if (down & kB) key(Key::Cancel);
        else if (down & kStart) key(Key::Apply);
        else if (down & kA) key(Key::Select);
        else if (down & kUp) key(Key::Up);
        else if (down & kDown) key(Key::Down);
        else if (down & kLeft) key(Key::Left);
        else if (down & kRight) key(Key::Right);
    }

    bool on_event(const void* raw) override {
        const auto& ev = *static_cast<const SDL_Event*>(raw);
        if (ev.type == SDL_EVENT_WINDOW_RESIZED) {
            windowW = ev.window.data1;
            windowH = ev.window.data2;
        }
        controls::note_event(raw);
        if (!controls::allow_event(raw)) return true;
        if (e.page == Page::None) return false;
        if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_RETURN && (ev.key.mod & SDL_KMOD_ALT))
            return false;
        if (e.capture) {
            const bool escape = ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE;
            const bool back = ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                              ev.gbutton.button == SDL_GAMEPAD_BUTTON_BACK;
            if (escape || back) e.capture = false;
            else if (controls::bind_event(e.bindings, e.device(), controls::Action(e.row), raw))
                e.capture = false;
            return ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                   ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                   ev.type == SDL_EVENT_MOUSE_WHEEL;
        }
        if (ev.type == SDL_EVENT_KEY_DOWN) {
            if (ev.key.repeat) return true;
            switch (ev.key.key) {
                case SDLK_UP: case SDLK_W: key(Key::Up); break;
                case SDLK_DOWN: case SDLK_S: key(Key::Down); break;
                case SDLK_PAGEUP: key(Key::PageUp); break;
                case SDLK_PAGEDOWN: key(Key::PageDown); break;
                case SDLK_LEFT: case SDLK_A: key(Key::Left); break;
                case SDLK_RIGHT: case SDLK_D: key(Key::Right); break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: key(Key::Select); break;
                case SDLK_ESCAPE: case SDLK_BACKSPACE: key(Key::Cancel); break;
                case SDLK_F12: return false;
                default: break;
            }
        } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            switch (ev.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_SOUTH: key(Key::Select, ev.gbutton.which); break;
                case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: key(Key::Cancel); break;
                case SDL_GAMEPAD_BUTTON_START: key(Key::Apply); break;
                case SDL_GAMEPAD_BUTTON_DPAD_UP: key(Key::Up); break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN: key(Key::Down); break;
                case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: key(Key::PageUp); break;
                case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: key(Key::PageDown); break;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT: key(Key::Left); break;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: key(Key::Right); break;
                default: break;
            }
        } else if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
            if (ev.gaxis.axis > SDL_GAMEPAD_AXIS_LEFTY) return true;
            auto* pad = SDL_GetGamepadFromID(ev.gaxis.which);
            if (!pad) return true;
            const int x = SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTX);
            const int y = SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTY);
            const int size = std::max(std::abs(x), std::abs(y));
            if (size < 9500) neutral = true;
            if (neutral && size > 20000) {
                key(std::abs(x) > std::abs(y) ? x > 0 ? Key::Right : Key::Left :
                                               y > 0 ? Key::Down : Key::Up);
                neutral = false;
            }
        } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
            wheel += ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -ev.wheel.y : ev.wheel.y;
            wheel = std::clamp(wheel, -8.f, 8.f);
            while (std::abs(wheel) >= 1) {
                key(wheel > 0 ? Key::Up : Key::Down);
                wheel += wheel > 0 ? -1.f : 1.f;
            }
        } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_MOTION) {
            const bool click = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (!click && controls::method() == Device::Gamepad) return true;
            if (click && ev.button.button == SDL_BUTTON_RIGHT) key(Key::Cancel);
            else {
                if (auto* window = SDL_GetWindowFromEvent(&ev))
                    SDL_GetWindowSize(window,&windowW,&windowH);
                pointer(click ? ev.button.x : ev.motion.x, click ? ev.button.y : ev.motion.y, click);
            }
        } else return false;
        return true;
    }
};
Options optionsMenu;
dream::host::Register registered(optionsMenu);
} // namespace

bool settings_open() { return optionsMenu.e.page != native::Page::None; }
SettingsAction poll_settings(Settings& proposed) { return optionsMenu.poll(proposed); }
void menu_buttons(std::uint16_t mask) { optionsMenu.buttons(mask); }
void draw_options(dream::render::Frame& frame) {
    // A menu can change between VBlank (input) and STARTRENDER (display).
    // Read the page again here without modifying navigation or focus.
    const auto shown = optionsMenu.memory ? native::current(*optionsMenu.memory) : optionsMenu.e.screen;
    optionsMenu.e.draw(frame,shown);
}
} // namespace utdc
