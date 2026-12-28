// Verify the NTSC-U menu stack and SDL routing, including the command that
// replaces the console's otherwise disabled keyboard and mouse buttons.
#include "options.h"
#include "dream/runtime/host_ext.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
namespace utdc::controls {
static bool editing, saved, locked;
Device method() { return Device::Keyboard; }
bool match_locked() { return locked; }
void custom_page(bool enabled) { editing = enabled; }
void save_bindings(const Bindings& b) { saved = true; activeBindings = b; }
void note_event(const void*) {}
bool allow_event(const void*) { return true; }
}
namespace {
void check(bool ok, const char* label) {
    if (!ok) { std::fprintf(stderr, "%s\n",label); std::exit(1); }
}
}
int main() {
    using namespace utdc;
    using namespace utdc::native;
    using namespace utdc::controls;
    check(SDL_Init(SDL_INIT_GAMEPAD), "SDL gamepads");
    auto sys = std::make_unique<dream::System>();
    auto& m = sys->memory;
    auto tick = [&] {
        for (auto* ext : dream::host::extensions()) ext->on_vblank(*sys);
    };
    auto key = [](SDL_Keycode k, SDL_Scancode scan = SDL_SCANCODE_UNKNOWN) {
        SDL_Event ev{};
        ev.type = SDL_EVENT_KEY_DOWN;
        ev.key.key = k;
        ev.key.scancode = scan;
        for (auto* ext : dream::host::extensions())
            if (ext->on_event(&ev)) return true;
        return false;
    };
    auto send = [](SDL_Event ev) {
        for (auto* ext : dream::host::extensions())
            if (ext->on_event(&ev)) return true;
        return false;
    };
    auto click = [&](float x, float y) {
        SDL_Event ev{};
        ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        ev.button.button = SDL_BUTTON_LEFT;
        ev.button.x = x + 80;
        ev.button.y = y;
        check(send(ev), "pointer event consumed");
    };
    SDL_Event size{};
    size.type = SDL_EVENT_WINDOW_RESIZED;
    size.window.data1=800;
    size.window.data2=480;
    send(size);
    currentSettings.wide = false;
    Settings draft;
    check(!key(SDLK_F2) && !key(SDLK_F1) && !settings_open(), "no independent host menus");
    constexpr Address root = 0x8ceee9e0, page = 0x8cc0dfe0, node = 0x8cc0df00, row = 0x8cc0d660;
    constexpr Address k = 0x8cfffc40, v = 0x8cfffc48;
    m.write32(rootSlot, root);
    m.write32(root + 16, page);
    m.write32(page + 40, menuClass);
    m.write32(page + 44, options);
    m.write32(page + 68, row);
    m.write32(page + 72, node);
    m.write32(node, row);
    m.write32(node+4, 0);
    m.write32(row+36, page);
    m.write32(row+40, buttonClass);
    m.write32(row+32, 0x607e0);
    m.write32(row+52, mouseAction);
    m.write32(k, 0x6c6f6f74);
    m.write32(k+4, 0x00706954);
    m.write32(v, 0x00303931);
    check(!command(m,root,k,v), "ignore unrelated tooltips");
    tick();
    check(m.read16(row+34) == 0 && m.read32(row+52) == activate, "enable video entry");
    auto enter = [&] {
        check(command(m,root,k,v), "Options native action");
        tick();
        check(editing && settings_open(), "parent blocked while editing");
    };
    enter();
    key(SDLK_RIGHT);
    key(SDLK_ESCAPE);
    check(poll_settings(draft)==SettingsAction::Cancel && !editing &&
          currentSettings.height==1080 && currentSettings.vsync, "cancel without modifying settings");
    enter();
    key(SDLK_PAGEDOWN);
    SDL_Event shoulder{};
    shoulder.type=SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    shoulder.gbutton.button=SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    send(shoulder);
    key(SDLK_RIGHT);
    for (int i=0; i<4; ++i) key(SDLK_DOWN);
    key(SDLK_RIGHT);
    key(SDLK_DOWN);
    key(SDLK_LEFT);
    key(SDLK_DOWN);
    key(SDLK_RIGHT);
    key(SDLK_DOWN);
    key(SDLK_DOWN);
    key(SDLK_RETURN);
    check(poll_settings(draft)==SettingsAction::Apply && draft.height==1440 &&
          !draft.vsync && draft.fps=="60" && draft.bots==7 && draft.unlock && !saved, "apply from Video and Game");
    enter();
    SDL_Event alt{};
    alt.type=SDL_EVENT_KEY_DOWN;
    alt.key.key=SDLK_RETURN;
    alt.key.mod=SDL_KMOD_ALT;
    check(!send(alt), "do not consume Alt+Enter");
    click(324,118);
    click(252,393);
    check(poll_settings(draft)==SettingsAction::Apply && draft.height==720, "left arrow decreases");
    m.write32(row+32,0x507dd);
    m.write32(row+52,keyboardAction);
    tick();
    enter();
    key(SDLK_RETURN);
    key(SDLK_P, SDL_SCANCODE_P);
    key(SDLK_UP);
    key(SDLK_UP);
    key(SDLK_RETURN);
    check(poll_settings(draft)==SettingsAction::Apply && saved &&
          activeBindings.keys[0]==SDL_SCANCODE_P, "capture from Keyboard and Mouse");
    enter();
    SDL_Event wheel{};
    wheel.type=SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y=-.25f;
    for (int n=0;n<60;++n) send(wheel);
    SDL_Event hover{};
    hover.type=SDL_EVENT_MOUSE_MOTION;
    hover.motion.x=450;
    hover.motion.y=94;
    send(hover);
    click(370,94);
    key(SDLK_G,SDL_SCANCODE_G);
    click(252,393);
    check(poll_settings(draft)==SettingsAction::Apply && activeBindings.keys[6]==SDL_SCANCODE_G &&
          activeBindings.keys[0]==SDL_SCANCODE_P, "wheel and hover keep scrolled rows in place");
    // 14 actions, ten weapon groups and four settings.
    enter();
    key(SDLK_PAGEDOWN);
    key(SDLK_PAGEDOWN);
    key(SDLK_RETURN);
    key(SDLK_6,SDL_SCANCODE_6);
    key(SDLK_PAGEDOWN);
    key(SDLK_PAGEDOWN);
    key(SDLK_UP);
    key(SDLK_RIGHT);
    key(SDLK_UP);
    key(SDLK_RIGHT);
    key(SDLK_PAGEUP);
    key(SDLK_PAGEUP);
    key(SDLK_PAGEUP);
    key(SDLK_PAGEUP);
    key(SDLK_RETURN);
    key(SDLK_J,SDL_SCANCODE_J);
    key(SDLK_UP);
    key(SDLK_UP);
    key(SDLK_RETURN);
    check(poll_settings(draft)==SettingsAction::Apply && activeBindings.keys[18]==SDL_SCANCODE_6 &&
          activeBindings.keys[19]==SDL_SCANCODE_5 && activeBindings.mouse_y==-1 && activeBindings.slope_look &&
          activeBindings.keys[0]==SDL_SCANCODE_J, "reach every keyboard row by page");
    enter();
    wheel.wheel.y=-1;
    for (int n=0;n<27;++n) send(wheel);
    click(370,232); // Sixth visible row on the last page: weapon 10.
    key(SDLK_END,SDL_SCANCODE_END);
    click(370,316);
    click(252,393);
    check(poll_settings(draft)==SettingsAction::Apply && activeBindings.keys[23]==SDL_SCANCODE_END &&
          activeBindings.keys[9]==SDL_SCANCODE_0 && !activeBindings.slope_look, "scrolled weapon and slope hit targets");
    enter();
    key(SDLK_UP);
    key(SDLK_UP);
    key(SDLK_UP);
    click(370,344);
    click(252,393);
    check(poll_settings(draft)==SettingsAction::Apply && activeBindings.keys==Bindings{}.keys &&
          activeBindings.mouse_y==1 && !activeBindings.slope_look, "reset the entire keyboard page");
    m.write32(page+44,controller);
    m.write32(row+32,presetId);
    m.write32(row+52,presetAction);
    tick();
    locked = true;
    enter();
    key(SDLK_RETURN);
    key(SDLK_ESCAPE);
    check(poll_settings(draft)==SettingsAction::Cancel, "avoid capture for an inactive device");
    locked = false;
    enter();
    key(SDLK_RETURN);
    SDL_Event button{};
    button.type=SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    button.gbutton.button=SDL_GAMEPAD_BUTTON_WEST;
    send(button);
    button.gbutton.button=SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    send(button);
    button.gbutton.button=SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    send(button);
    for (int i=0;i<13;++i) key(SDLK_DOWN);
    key(SDLK_RIGHT);
    click(252,393);
    check(poll_settings(draft)==SettingsAction::Apply && activeBindings.pad[0]==SDL_GAMEPAD_BUTTON_WEST &&
          activeBindings.deadzone==21, "gamepad bindings and dead zone");
    // Test the unsaved intensity on the actual SDL device that pressed A.
    struct Motors { Uint16 low = 0, high = 0; } motors;
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.userdata = &motors;
    desc.Rumble = [](void* user, Uint16 low, Uint16 high) {
        *static_cast<Motors*>(user) = {low, high};
        return true;
    };
    const auto id = SDL_AttachVirtualJoystick(&desc);
    auto* pad = SDL_OpenGamepad(id);
    check(pad, "open virtual rumble controller");
    button.gbutton.which = id;
    button.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    auto go_to_strength = [&] {
        enter();
        for (int i=0; i<5; ++i) key(SDLK_UP); // Cancel, Accept, Reset, Test, Strength
    };
    go_to_strength();
    for (int i=0; i<5; ++i) key(SDLK_LEFT);
    key(SDLK_DOWN);
    send(button);
    check(motors.low && motors.high && motors.low <= 32768 && motors.high <= 32768,
          "test should rumble both motors at half strength before saving");
    key(SDLK_ESCAPE);
    check(poll_settings(draft)==SettingsAction::Cancel && !motors.low && !motors.high,
          "leaving the page should stop the preview");
    check(activeBindings.rumble == 100, "preview changed saved strength");
    go_to_strength();
    for (int i=0; i<12; ++i) key(SDLK_LEFT);
    key(SDLK_DOWN);
    send(button);
    check(!motors.low && !motors.high, "preview ignored zero strength");
    key(SDLK_UP);
    key(SDLK_RIGHT);
    key(SDLK_RIGHT);
    key(SDLK_RIGHT);
    click(252,393);
    check(poll_settings(draft)==SettingsAction::Apply && activeBindings.rumble == 30,
          "strength must save in ten percent steps");
    go_to_strength();
    key(SDLK_DOWN);
    key(SDLK_DOWN);
    send(button);
    click(252,393);
    check(poll_settings(draft)==SettingsAction::Apply && activeBindings.rumble == 100,
          "reset defaults should reset vibration");
    SDL_CloseGamepad(pad);
    SDL_DetachVirtualJoystick(id);
    enter();
    m.write32(root+16,0);
    tick();
    check(!settings_open() && !editing, "release input if parent disappears");
    m.write32(root+16,page);
    m.write32(page+44,0x8c2102d4);
    m.write32(row+32,0x000b0bcb);
    m.write32(row+52,0x8c2103d8);
    tick();
    bool quit = false;
    dream::host::host_controls().quit = [&] { quit = true; };
    enter();
    key(SDLK_RETURN);
    check(poll_settings(draft)==SettingsAction::Cancel && !quit, "quit defaults to stay");
    enter();
    key(SDLK_RIGHT);
    key(SDLK_RETURN);
    check(poll_settings(draft)==SettingsAction::Cancel && quit, "explicit quit instead of browser");
    dream::host::host_controls().quit = {};
    SDL_Quit();
}
