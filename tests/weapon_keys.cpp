// Isolated NTSC-U fixture for the number keys. Fresh profile, no physical
// gamepads: --quick --rtc-seed 1 --bots 0 --no-audio --rumble 0 with
// --frame-rate original, 60 or unlocked and --max-frames 14000. The run ends
// with "Weapon keys: passed" once the guest has reacted to every step.
#include "controls.h"
#include "settings.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
using namespace utdc::controls;
using Address = std::uint32_t;

class WeaponKeysTest final : public dream::host::Extension {
    dream::Memory* m = nullptr;
    Address pawn = 0;
    unsigned step = 0, waited = 0;
    bool complete = false, loading_press = false;
    std::string active, pending, before;

    void check(bool value, const char* reason) {
        if (value) return;
        std::fprintf(stderr, "Weapon keys test failed: %s (step %u, active %s, pending %s)\n",
                     reason, step, active.c_str(), pending.c_str());
        std::exit(2);
    }
    static bool valid(Address a) { return a >= 0x8c000000 && a < 0x8cfff000 && a % 4 == 0; }
    std::string class_name(Address object) {
        if (!valid(object) || !valid(m->read32(object + 36))) return "None";
        const auto entry = m->read32(m->read32(0x8c272270) + 4 * m->read32(m->read32(object + 36) + 32));
        std::string text;
        for (unsigned i = 0; valid(entry) && i < 24; ++i) {
            const char ch = static_cast<char>(m->read8(entry + 12 + i));
            if (!ch) break;
            text += ch;
        }
        return text;
    }
    void send(SDL_Event ev) { check(SDL_PushEvent(&ev), "SDL event queue"); }
    void key(SDL_Scancode code, bool down) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        ev.key.down = down;
        ev.key.scancode = code;
        ev.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false);
        send(ev);
    }
    void tap(SDL_Scancode code) { key(code, true); key(code, false); }
    void click(bool down) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        ev.button.button = SDL_BUTTON_LEFT;
        ev.button.down = down;
        send(ev);
    }
    // Borrow the guest string behind key 1 for a console command. The ten
    // strings are adjacent, so a longer one fits. Restored by the next step.
    void console(const char* text) {
        for (unsigned i = 0; !i || text[i - 1]; ++i) m->write8(0x8c20cd60 + i, static_cast<std::uint8_t>(text[i]));
        tap(SDL_SCANCODE_1);
    }
    void restore() {
        for (unsigned n = 1; n <= 10; ++n) {
            const auto text = "SwitchWeapon " + std::to_string(n);
            for (unsigned i = 0; i < 16; ++i)
                m->write8(0x8c20cd60 + (n - 1) * 16 + i, static_cast<std::uint8_t>(i < text.size() ? text[i] : 0));
        }
    }
    void next() {
        std::printf("Weapon keys: step %u ok, active %s\n", step, active.c_str());
        ++step;
        waited = 0;
        before = active;
    }
    void expect(const char* weapon) {
        if (active == weapon && pending == "None") next();
        else check(waited < 900, weapon);
    }
    void unchanged(const char* reason) {
        check(active == before && pending == "None", reason);
        if (waited > 240) next();
    }

public:
    const char* name() const override { return "UT weapon keys test"; }
    void on_start(dream::System& sys) override {
        check(!SDL_HasGamepad(), "requires all ports free");
        m = &sys.memory;
    }
    void on_stop(dream::System&, const char*) override {
        check(complete, "stopped early");
        std::printf("Weapon keys: passed at %s\n", utdc::currentSettings.fps.c_str());
    }
    void on_vblank(dream::System& sys) override {
        if (complete || !match_locked()) return;
        // A key pressed while Babylon is loading must not reach the next pawn.
        // Make a leaked command observable even before the player has weapons.
        if (!loading_press) {
            loading_press = true;
            console("open dm-deck16-dc?numbots=0");
        }
        if (sys.spg.frames() < 1900) return;
        if (!step && !waited) restore();
        // The quick boot has a stable local DCViewport.
        constexpr Address view = 0x8ca695e0;
        pawn = m->read32(view + 48);
        check(valid(pawn) && m->read32(pawn + 0x458) == view, "quick-boot viewport changed");
        active = class_name(m->read32(pawn + 0x2c4));
        pending = class_name(m->read32(pawn + 0x2c8));
        const int health = static_cast<int>(m->read32(pawn + 0x31c));
        const auto at = waited++;
        switch (step) {
        case 0:  // Join, with the stock Enforcer and Impact Hammer.
            if (at % 120 == 0 || at % 120 == 10) click(at % 120 == 0);
            if (active == "Enforcer" && at % 120 > 20) expect("Enforcer");
            check(at < 1200, "join");
            break;
        case 1:
            if (!at) key(SDL_SCANCODE_1, true);
            expect("ImpactHammer");
            break;
        case 2: if (!at) tap(SDL_SCANCODE_2); expect("Enforcer"); break;
        case 3:  // 1 is still down. It must not take the weapon back.
            unchanged("held key repeated");
            if (step == 4) key(SDL_SCANCODE_1, false);
            break;
        case 4: if (!at) tap(SDL_SCANCODE_5); unchanged("selected a missing Pulse Gun"); break;
        case 5: if (!at) tap(SDL_SCANCODE_0); unchanged("selected a missing Sniper Rifle"); break;
        case 6:  // Drop a Pulse Gun ahead, then pick it up.
            if (!at) console("SUMMON Botpack.PulseGun");
            if (at == 60) { restore(); key(SDL_SCANCODE_W, true); }
            if (at > 60 && active == "PulseGun" && pending == "None") { key(SDL_SCANCODE_W, false); next(); }
            check(at < 900, "Pulse Gun pickup");
            break;
        case 7: if (!at) tap(SDL_SCANCODE_2); expect("Enforcer"); break;
        case 8: if (!at) tap(SDL_SCANCODE_5); expect("PulseGun"); break;
        case 9:  // The last of several quick presses wins.
            if (!at) { tap(SDL_SCANCODE_1); tap(SDL_SCANCODE_2); }
            expect("Enforcer");
            break;
        case 10:  // A request made in the pause menu must not survive it.
            if (!at) tap(SDL_SCANCODE_ESCAPE);
            if (at == 120) check(menu_open(), "pause menu");
            if (at == 121) tap(SDL_SCANCODE_5);
            if (at == 180) tap(SDL_SCANCODE_RETURN);  // Continue
            check(active == before && pending == "None", "switched from the pause menu");
            check(at < 900, "resume");
            if (at > 480 && !menu_open()) next();
            break;
        case 11:  // Die, ask for a weapon as a corpse, then respawn.
            if (!at) console("SUICIDE");
            if (at == 40) { restore(); check(health <= 0, "suicide"); tap(SDL_SCANCODE_1); }
            if (at > 40 && at < 100) check(active == "None" && pending == "None", "dead player switched");
            if (at > 200 && (at % 120 == 0 || at % 120 == 10)) click(at % 120 == 0);
            if (at > 200 && at % 120 > 20 && health > 0 && active == "Enforcer") next();
            check(at < 1500, "respawn");
            break;
        case 12: if (!at) tap(SDL_SCANCODE_1); expect("ImpactHammer"); break;
        default:
            complete = true;
            if (auto& quit = dream::host::host_controls().quit) quit();
        }
    }
};
WeaponKeysTest test;
dream::host::Register registration(test);
}
