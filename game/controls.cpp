#include "controls.h"
#include "rumble.h"
#include "utdc.h"

#include "settings.h"
#include "ram.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <SDL3/SDL.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dream/render/vk/window.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/maple/maple.h"
#include "dream/runtime/sh4/abi.h"
#include "dream/runtime/system.h"
#include "dreamcomp/hook.h"

namespace utdc::controls {
namespace {

using Address = std::uint32_t;
using dream::Memory;

// UTDC NTSC-U v1.000. Follow UInput::ReadInput (8c0ca960) and the float
// property lookup in UInput (8c0c9d00) rather than hard-coding pawn addresses.
// A new map, death or split-screen session can replace a player's pawn.
bool in_ram(Address address) {
    return (address & 3) == 0 && address >= 0x8c000000u && address < utdc::ramEnd;
}

using NameBuffer = std::array<char, 24>;
std::string_view object_name(Memory& m, Address field, NameBuffer& text) {
    // FName lookup, 8c165040. Index is at UObject+32, text at FNameEntry+12.
    if (!in_ram(field)) return {};
    const Address names = m.read32(0x8c272270u);
    const auto index = m.read32(field + 32);
    if (index >= 65536 || index >= m.read32(0x8c272274u) || !in_ram(names + index * 4))
        return {};
    const auto entry = m.read32(names + index * 4);
    if (!in_ram(entry))
        return {};
    for (unsigned i = 0; i < text.size(); ++i) {
        const auto ch = m.read8(entry + 12 + i);
        if (!ch)
            return {text.data(), i};
        text[i] = static_cast<char>(ch);
    }
    return {};
}

struct Properties {
    Address pawn_class = 0;
    std::array<Address, 4> offset{};
    Address location = 0, rotation = 0, owner = 0;
    Address show_menu = 0;
    std::uint32_t menu_mask = 0;
    Address aim_flags = 0;
    std::uint32_t disable_aim_mask = 0;
    Address level_flags = 0, center_view = 0;
    std::uint32_t level_mask = 0;

    bool ready() const {
        return std::all_of(offset.begin(), offset.end(), [](Address n) { return n != 0; });
    }

    void resolve(Memory& m, Address type, bool trace) {
        constexpr std::array<std::string_view, 4> names{"aStrafe", "aBaseY", "aBaseX", "aLookUp"};
        const Address float_class = m.read32(0x8c27a3bcu);
        *this = {};
        if (!in_ram(float_class))
            return;
        pawn_class = type;
        for (unsigned level = 0; level < 32 && in_ram(type); ++level, type = m.read32(type + 40)) {
            Address field = m.read32(type + 56);
            for (unsigned i = 0; i < 2048 && in_ram(field); ++i, field = m.read32(field + 44)) {
                const auto off = m.read32(field + 72);
                if (off < 40 || off > 0xff0 || (off % 4) != 0)
                    continue;
                NameBuffer text;
                const auto name = object_name(m, field, text);
                if (name == "bShowMenu") {
                    show_menu = off;
                    menu_mask = m.read32(field + 0x5c);  // UBoolProperty::BitMask
                }
                if (name == "bReducedVis") {
                    aim_flags = off;
                    disable_aim_mask = m.read32(field + 0x5c);
                }
                if (name == "bSnapToLevel") {
                    level_flags = off;
                    level_mask = m.read32(field + 0x5c);
                }
                if (name == "bSnapLevel") center_view = off;  // byte, not a bit
                if (name == "Owner") owner = off;
                if (name == "Location") location = off;
                if (trace && name == "ViewRotation") rotation = off;
                if (!(m.read32(field + 60) & 4) || m.read32(field + 36) != float_class)
                    continue;
                for (unsigned key = 0; key < names.size(); ++key)
                    if (name == names[key])
                        offset[key] = off;
            }
        }
        if (trace)
            std::printf("Dual-stick: class=%08x aStrafe=%x aBaseY=%x aBaseX=%x aLookUp=%x "
                        "Location=%x ViewRotation=%x\n", pawn_class, offset[0], offset[1],
                        offset[2], offset[3], location, rotation);
    }
};

// Keep a press long enough to survive an NTSC input tick even if its down and
// up events arrived in the same poll. The wheel is an impulse with no key-up.
struct InputButton {
    bool down = false;
    int pulse = 0;
    bool held() const { return down || pulse > 0; }
    void press(bool held_down) { down = held_down; pulse = 3; }
    void tick() { if (pulse > 0) --pulse; }
};

struct PcInput {
    std::array<InputButton, wheel_down_code + 1> keys{};
    MouseMotion motion;
    Wheel wheel;
    int weapon = 0;  // last requested group, until the game takes it
    bool held(int code) const { return code != unbound && keys[code].held(); }
    bool held(Action action) const { return held(activeBindings.keys[static_cast<int>(action)]); }
    void tick() { for (auto& button : keys) button.tick(); }
};

std::atomic<bool> capture_requested{false};

struct PadInput {
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
    Sint16 x = 0, y = 0, rx = 0, ry = 0, lt = 0, rt = 0;
    bool dual = false;
    bool held(Action action) const {
        const int code = activeBindings.pad[static_cast<int>(action)];
        if (code == unbound) return false;
        if (code == trigger_left) return lt >= 10000;
        if (code == trigger_right) return rt >= 10000;
        return buttons[code];
    }
    bool neutral(bool menu) const {
        return !std::any_of(buttons.begin(), buttons.end(), [](bool b){ return b; }) &&
            lt < 10000 && rt < 10000 &&
            (menu || std::max({std::abs(x), std::abs(y), std::abs(rx), std::abs(ry)}) < 12000);
    }
};

struct Player {
    Sticks sticks{};
    Shortcut shortcut;
    MenuNavigation navigation;
    PadInput pad;
    CenterView center;
    bool center_held = false;
    bool menu = false, wait_neutral = false;
    Properties properties;
    Address pawn = 0;
    rumble::Track motors;
};

// The guest converts these 10 digital/trigger channels to UT aliases during
// viewport creation (0x8c079330). Give all three controller presets the same
// logical buttons, including Duck and ShowScores on the two former strafe
// channels. Only the in-memory presets change. Never touch USER.INI or the VMU.
struct GuestChannels {
    static constexpr Address presets = 0x8c27ac20u;
    static constexpr std::array<std::uint8_t, 10> actions{6, 4, 3, 32, 0, 5, 10, 11, 1, 2};
    std::array<std::uint8_t, actions.size() * 3> saved{};
    bool active = false;

    void use(Memory& m, bool modern) {
        if (modern == active) return;
        if (m.read32(presets) != 0x20030406u || m.read32(0x8c27ab88u) != 0x8c20cc78u)
            return;
        for (unsigned row = 0; row < 3; ++row)
            for (unsigned i = 0; i < actions.size(); ++i) {
                const auto addr = presets + row * 21 + i;
                auto& original = saved[row * actions.size() + i];
                if (modern) {
                    original = m.read8(addr);
                    m.write8(addr, actions[i]);
                } else if (m.read8(addr) == actions[i]) {
                    m.write8(addr, original);
                }
            }
        active = modern;
    }
};

// The console's keyboard page filled UInput with commands from this table:
// KC[port] in USER.INI holds one two-digit index per key, and its default
// "30 21 22 .. 29" for 0 to 9 selects entries 21 to 30, "SwitchWeapon 1" to
// "SwitchWeapon 10" (parsed at 0x8c0796e0). Run the same guest strings.
struct WeaponCommands {
    static constexpr Address aliases = 0x8c27ab88u;
    static constexpr Address log = 0x8c258320u;  // GLog, passed to every Exec

    // DCViewport's FExec at +44, called as in its own SETAUTOAIM (0x8c0796a2).
    // PlayerPawn.SwitchWeapon keeps every rule of the game: it ignores groups
    // without a carried weapon, and Dying, PlayerWaking and Spectator override
    // it to do nothing. UInput runs held commands inside ReadInput as well.
    static void select(dream::sh4::Ctx& c, Memory& m, Address viewport, int slot) {
        const Address exec = viewport + 44;
        const Address entry = m.read32(exec) + 8;  // adjustment, function
        if (m.read32(aliases) != 0x8c20cc78u || !in_ram(entry))
            return;
        // The callee preserves the rest of ReadInput's incoming state.
        const auto input = c.r[4];
        const auto seconds = c.fr[4];
        c.r[4] = exec + static_cast<Address>(static_cast<std::int16_t>(m.read16(entry)));
        c.r[5] = m.read32(aliases + static_cast<Address>(20 + slot) * 4);
        c.r[6] = m.read32(log);
        dream::sh4::call_indirect(c, m, m.read32(entry + 4));
        c.r[4] = input;
        c.fr[4] = seconds;
    }
};

class Controls final : public dream::host::Extension {
public:
    std::array<Player, 4> players;
    MatchRoute route;
    PadPorts pads;
    GuestChannels channels;
    std::uint32_t previous_url = 0;
    PcInput pc;
    bool custom = false, was_paused = false, release_script = false, focused = true;
    std::uint16_t scripted = 0xffff;
    bool enabled = true, invert_y = false, test = false, neutral = false;
    std::uint64_t frame = 0;
    unsigned samples = 0, simultaneous = 0;
    unsigned updates = 0;
    double elapsed = 0;
    std::uint64_t start_cycles = 0;
    SDL_JoystickID virtual_id = 0;
    SDL_Gamepad* virtual_pad = nullptr;

    bool keyboard() const { return route.selected == Device::Keyboard; }
    bool paused() const {
        return route.locked && std::any_of(players.begin(), players.end(),
                                           [](const auto& p){return p.menu;});
    }
    bool feedback_enabled(Memory& m, unsigned port) const {
        if (!focused || !route.locked || custom || paused() || !activeBindings.rumble ||
            (!port && keyboard()) || !pads.devices[port]) return false;
        const auto& p = players[port];
        if (!p.pawn || m.read32(p.pawn + 36) != p.properties.pawn_class) return false;
        // DCViewport::Exec checks VE[port] at +0x180 before VIBRATE (8c07a31e).
        const auto view = m.read32(p.pawn + 0x458);
        return in_ram(view) && m.read32(view + 48) == p.pawn &&
               m.read16(view + 0x100) == port && m.read32(view + 0x180) != 0;
    }

    // NTSC-U UObject::ProcessInternal, after binding the script parameters.
    // FFrame holds the function (+4), object (+8) and locals (+16). Read only
    // the current call. In particular no addresses survive a change of map.
    void feedback(Memory& m, Address actor, Address stack) {
        using rumble::Event;
        if (!route.locked || !activeBindings.rumble || !focused || custom ||
            !pads.reserved || (pads.reserved == 1 && keyboard()) || !rumble::enabled() || !in_ram(actor) ||
            (stack & 3) || stack < 0x8c000000u || stack > 0x8cffffecu ||
            m.read32(stack + 8) != actor) return;
        NameBuffer function_name;
        const auto event = rumble::script_event(object_name(m, m.read32(stack + 4), function_name));
        if (event == Event::None) return;
        const bool area = event == Event::HurtRadius;
        const bool damage = event == Event::PlayHit || event == Event::PlayDeathHit;
        const auto args = m.read32(stack + 16);
        if ((area || damage) && ((args & 3) || args < 0x8c000000u || args > utdc::ramEnd - 28)) return;
        for (unsigned port = 0; port < players.size(); ++port) {
            auto& p = players[port];
            if (!feedback_enabled(m, port)) continue;
            rumble::Effect effect;
            if (area) {
                // HurtRadius(damage, radius, type, momentum, hitLocation)
                if (!p.properties.location || static_cast<int>(m.read32(p.pawn + 0x31c)) <= 0) continue;
                const auto delta = [&](Address axis) {
                    return dreamcomp::read_f32(m, p.pawn + p.properties.location + axis) -
                           dreamcomp::read_f32(m, args + 16 + axis);
                };
                effect = rumble::blast(dreamcomp::read_f32(m, args), dreamcomp::read_f32(m, args + 4),
                                       std::hypot(delta(0), delta(4), delta(8)));
            } else if (damage) {
                if (actor != p.pawn) continue;
                effect = event == Event::PlayDeathHit ? rumble::death() : rumble::hit(dreamcomp::read_f32(m, args));
            } else {
                const auto weapon = m.read32(p.pawn + 0x2c4);
                if (!in_ram(weapon)) continue;
                NameBuffer class_name;
                const auto type = object_name(m, m.read32(actor + 36), class_name);
                // The second Enforcer is a separate weapon owned by the same pawn.
                if (actor != weapon && !((type == "Enforcer" || type == "DoubleEnforcer") &&
                    p.properties.owner && m.read32(actor + p.properties.owner) == p.pawn)) continue;
                effect = rumble::recoil(type, event);
            }
            if (effect.kind != rumble::Kind::None)
                p.motors.play(effect, activeBindings.rumble, SDL_GetTicks());
        }
    }
    // A weapon key is a command rather than a held channel. Request it once
    // per press, and never from a menu, a text entry or the bindings page.
    void press(int code, bool down) {
        pc.keys[code].press(down);
        const int slot = weapon_slot(activeBindings, code);
        if (slot && route.locked && !paused()) pc.weapon = slot;
    }
    void poll_wheel() {
        if (const int step = pc.wheel.take())
            press(step < 0 ? wheel_down_code : wheel_up_code, false);
    }
    void flush() {
        pc = {};
        for (auto& p : players) {
            p.motors.stop();
            p.sticks = {};
            p.center = {};
            p.center_held = false;
            p.navigation = {};
            p.wait_neutral = true;
        }
    }
    void enter() {
        if (route.locked) return;
        if (test) route.intent(Device::Gamepad);
        route.start(SDL_HasGamepad() ? Device::Gamepad : Device::Keyboard);
        channels.use(system->memory, enabled || keyboard());
        flush();
        std::printf("Input: locked to %s\n", keyboard() ? "keyboard and mouse" : "gamepad");
    }
    void leave() {
        if (!route.locked) return;
        channels.use(system->memory, false);
        route.leave();
        flush();
        for (auto& p : players) {
            p.menu = false;
            p.pawn = 0;
        }
        std::printf("Input: frontend unlocked\n");
    }
    dream::System* system = nullptr;
    const char* name() const override { return "UT keyboard, mouse and gamepads"; }

    void adjust_args(std::vector<std::string>& args) override {
        std::erase_if(args, [this](const std::string& arg) {
            if (arg == "--dual-stick") enabled = true;
            else if (arg == "--classic-pad") enabled = false;
            else if (arg == "--invert-y") invert_y = true;
            else if (arg == "--test-sticks" || arg == "--test-neutral") {
                test = true;
                neutral = arg == "--test-neutral";
            } else return false;
            return true;
        });
    }

    void usage(std::FILE* out) override {
        std::fputs("  --dual-stick           left move/strafe, right aim (default)\n"
                   "  --classic-pad          keep Dreamcast stick bindings\n"
                   "  --invert-y             reverse vertical look\n"
                   "  --test-sticks          simulate axes in quick play from frame 1900\n"
                   "  --test-neutral         the same virtual pad with both sticks centred\n", out);
    }

    void on_start(dream::System& sys) override {
        system = &sys;
        apply_settings(sys, enabled, invert_y);
        std::ifstream in(utdc::data_file("user/controls-v2.txt"));
        if (in && !read_profile(in, activeBindings))
            std::fprintf(stderr, "Input: invalid controls-v2.txt, using defaults\n");
        if (!test)
            return;
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.name = "UT dual-stick test";
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        virtual_id = SDL_AttachVirtualJoystick(&desc);
        if (virtual_id)
            virtual_pad = SDL_OpenGamepad(virtual_id);
        if (!virtual_pad)
            std::fprintf(stderr, "Dual-stick test: virtual SDL gamepad unavailable: %s\n",
                         SDL_GetError());
        else
            std::printf("Dual-stick: virtual SDL gamepad connected\n");
    }

    void on_vblank(dream::System& sys) override {
        // Use the travel URL to lock before map loading, and unlock before
        // the frontend polls input again, including after a completed match.
        constexpr Address travel = 0x8c271a54u;
        auto& m = sys.memory;
        const auto url = m.read32(travel);
        if (url != previous_url) {
            pc.motion = {};
            pc.weapon = 0;
            previous_url = url;
        }
        if (frontend_url([&](unsigned i) { return m.read8(travel + i); })) leave();
        else if (url && (url & 0xffu) >= 0x20 && (url & 0xffu) < 0x7f) enter();

        // Pausing can suspend UInput entirely: sample the verified pawn's
        // bShowMenu flag while the corresponding player is still present.
        if (route.locked) {
            const auto now = SDL_GetTicks();
            for (auto& p : players) {
                p.motors.tick(now);
                if (!p.pawn || !p.properties.show_menu) continue;
                if (m.read32(p.pawn + 36) != p.properties.pawn_class) {
                    if (&p == &players[0]) pc.motion = {};
                    p.menu = false;
                    p.pawn = 0;
                    p.motors.stop();
                    continue;
                }
                p.menu = (m.read32(p.pawn + p.properties.show_menu) & p.properties.menu_mask) != 0;
            }
        }
        if (!virtual_pad)
            return;
        auto* joystick = SDL_GetGamepadJoystick(virtual_pad);
        const auto f = sys.spg.frames();
        if (f == 1900)
            start_cycles = sys.ctx.cycles;
        if (neutral)
            return;
        std::array<std::int16_t, 4> values{};
        if (f >= 1950 && f < 2010) values[0] = 24000;
        if (f >= 2010 && f < 2070) values[1] = -21500;
        if (f >= 2070 && f < 2130) values[2] = 17500;
        if (f >= 2130 && f < 2190) values[3] = -16500;
        if (f >= 2190 && f < 2250) values = {-22000, -17000, -16000, 15000};
        for (int axis = 0; axis < 4; ++axis)
            SDL_SetJoystickVirtualAxis(joystick, axis, values[axis]);
        SDL_UpdateJoysticks();
    }

    void on_stop(dream::System& sys, const char*) override {
        for (auto& p : players) p.motors.bind(0);
        capture_requested = false;
        update_mouse_capture();
        system = nullptr;
        if (virtual_pad)
            SDL_CloseGamepad(virtual_pad);
        if (virtual_id)
            SDL_DetachVirtualJoystick(virtual_id);
        if (test)
            std::printf("Dual-stick: %u active game updates, %u with all four axes, "
                        "P1 since 1900: %u updates %.6f game seconds, %.6f device seconds\n",
                        samples, simultaneous, updates, elapsed,
                        start_cycles ? static_cast<double>(sys.ctx.cycles - start_cycles) / 200e6 : 0.0);
    }

    void apply(dream::sh4::Ctx& c, Memory& m) {
        const Address input = c.r[4];
        const float seconds = c.fr[4];
        if (!frame || !in_ram(input) || !(seconds > 0 && seconds <= 1) || !m.read32(0x8c2584dcu))
            return;
        const Address viewport = m.read32(input + 0xea0);
        if (!in_ram(viewport))
            return;
        const Address pawn = m.read32(viewport + 48);
        const unsigned port = m.read16(viewport + 0x100);
        // PlayerPawn.Player must point back to this viewport, including after travel.
        if (!in_ram(pawn) || port >= players.size() || m.read32(pawn + 0x458) != viewport)
            return;
        auto& player = players[port];
        auto& p = player.properties;
        // The route locks before the first ReadInput. Never replay a command
        // from a loading screen or a previous pawn on the newly attached one.
        if (player.pawn != pawn) {
            if (!port) pc.weapon = 0;
            player.center = {};
            player.motors.stop();
        }
        const auto type = m.read32(pawn + 36);
        if (type != p.pawn_class)
            p.resolve(m, type, test);
        // UInput keeps running in the pause menu, even while the world is
        // stopped. Use the pawn's flag so dismissing via Continue also works.
        player.pawn = pawn;
        player.menu = p.show_menu && (m.read32(pawn + p.show_menu) & p.menu_mask);
        if (player.menu || custom || !route.locked) {
            player.sticks = {};
            if (!port)
                utdc::activeFrames = 0;
            return;
        }
        if (!port)
            utdc::note_game_input();
        if (!p.ready()) return;
        if (const int slot = !port && keyboard() ? std::exchange(pc.weapon, 0) : 0)
            WeaponCommands::select(c, m, viewport, slot);
        // On NTSC-U, PlayerPawn.SetAutoAim(B) sets bReducedVis = !B.
        // The frontend saves Auto Aim per DCViewport but the new map's
        // pawn can lose it. Mirror it per player, keeping mouse aim manual.
        if (p.aim_flags && p.disable_aim_mask) {
            const auto setting = m.read8(viewport + 0x102);
            const auto flags = m.read32(pawn + p.aim_flags);
            const bool disabled = setting == 0 || (!port && keyboard());
            const auto updated = disabled ? flags | p.disable_aim_mask : flags & ~p.disable_aim_mask;
            if (setting <= 1 && updated != flags)
                m.write32(pawn + p.aim_flags, updated);
        }
        // While walking, PlayerWalking.PlayerMove replaces ViewRotation.Pitch
        // with the slope ahead (FindStairRotation, 8c0ec100) or 0 on the flat,
        // as long as bLousyController, bAlwaysLevel and bSnapToLevel are set.
        // The console cleared bLousyController if a mouse was plugged in (input
        // poll, 8c07ad80), so only pads were levelled. The port feeds the mouse
        // through a pad and that flag also drives aim help, bot damage and
        // rockets. Drop bSnapToLevel instead, the bit behind the per-player
        // Slope Look switch of the Controller page (SL[port], 8c079664). New
        // pawns start with it set, hence every update. Pads keep that switch.
        if (!port && keyboard() && p.level_flags && p.level_mask) {
            const auto flags = m.read32(pawn + p.level_flags);
            const auto updated = activeBindings.slope_look ? flags | p.level_mask : flags & ~p.level_mask;
            if (updated != flags)
                m.write32(pawn + p.level_flags, updated);
        }
        if (!enabled && !(keyboard() && !port))
            return;
        // USER.INI defines CenterView as "Button bSnapLevel", which the console
        // bound to End. No pad preset uses it, so the byte is ours to write.
        if (p.center_view)
            m.write8(pawn + p.center_view, player.center.step(player.center_held, seconds));
        if (test && !port && frame >= 1900) {
            ++updates;
            elapsed += seconds;
        }

        auto delta = axes(player.sticks, seconds, invert_y);
        if (!port && keyboard()) {
            const auto raw = pc.motion.consume();
            const auto mouse = mouse_axes(raw.x, raw.y, activeBindings.mouse_sensitivity,
                                           activeBindings.mouse_y == -1);
            delta[2] = mouse.x;
            delta[3] = mouse.y;
        } else {
            const float speed = static_cast<float>(activeBindings.stick_sensitivity) * 0.01f;
            delta[2] *= speed;
            delta[3] *= speed;
        }
        unsigned active = 0;
        for (unsigned i = 0; i < delta.size(); ++i) {
            if (!delta[i])
                continue;
            const auto address = pawn + p.offset[i];
            dreamcomp::write_f32(m, address, dreamcomp::read_f32(m, address) + delta[i]);
            ++active;
        }
        if (test) {
            samples += active != 0;
            simultaneous += active == 4;
            if (frame >= 1900 && frame % 15 == 0 && p.location && p.rotation)
                std::printf("Dual-stick: frame=%llu player=%u dt=%.6f sum=%.6f "
                            "xyz=%.1f,%.1f,%.1f pitch=%d yaw=%d axes=%.2f,%.2f,%.2f,%.2f\n",
                            static_cast<unsigned long long>(frame), port, seconds, elapsed,
                            dreamcomp::read_f32(m, pawn + p.location),
                            dreamcomp::read_f32(m, pawn + p.location + 4),
                            dreamcomp::read_f32(m, pawn + p.location + 8),
                            static_cast<int>(m.read32(pawn + p.rotation)),
                            static_cast<int>(m.read32(pawn + p.rotation + 4)),
                            delta[0], delta[1], delta[2], delta[3]);
        }
    }
};

Controls controls;
dream::host::Register registration(controls);

void navigate(MenuNavigation& nav, dream::maple::ControllerState& pad) {
    using namespace dream::maple;
    constexpr std::array<unsigned, 5> buttons{0, kUp, kDown, kLeft, kRight};
    MenuNavigation::Direction digital = MenuNavigation::None;
    for (unsigned i = 1; i < buttons.size(); ++i)
        if (!(pad.buttons & buttons[i])) {
            digital = static_cast<MenuNavigation::Direction>(i);
            break;
        }
    const auto dir = nav.step(pad.joy_x - 128, pad.joy_y - 128, digital);
    pad.joy_x = pad.joy_y = 128;
    pad.buttons |= kUp | kDown | kLeft | kRight;
    pad.buttons = static_cast<std::uint16_t>(pad.buttons & ~buttons[dir]);
}

}  // namespace

void apply_settings(dream::System& sys, bool dual, bool invert) {
    controls.enabled = dual;
    controls.invert_y = invert;
    // NTSC-U ULevel::Tick clamps DeltaSeconds. Above 200 updates/s
    // the stock floor speeds up the world. Restore it on leaving unlocked.
    constexpr Address min_step = 0x8c0d2cecu;
    const auto floor = dreamcomp::read_f32(sys.memory, min_step);
    if ((floor == 0.005f || floor == 0.0001f) &&
        dreamcomp::read_f32(sys.memory, min_step + 4) == 0.4f)
        dreamcomp::write_f32(sys.memory, min_step, utdc::unlocked ? 0.0001f : 0.005f);
}

bool menu_open() { return controls.paused(); }
bool match_locked() { return controls.route.locked; }
Device method() { return controls.route.selected; }

unsigned ports(unsigned connected) {
    return match_locked() ? std::max(connected, controls.pads.reserved) : connected;
}

void native_rumble(unsigned port, float power, unsigned ms) {
    if (port < controls.players.size() && controls.system &&
        controls.feedback_enabled(controls.system->memory, port))
        controls.players[port].motors.native(power, ms, activeBindings.rumble, SDL_GetTicks());
}

void custom_page(bool open) {
    if (controls.custom == open) return;
    controls.custom = open;
    // The presenter may close a page between the VBlank that injected a
    // press and the next pad sample. Invalidate that cached press as well.
    if (controls.scripted != 0xffff) {
        controls.release_script = true;
        controls.scripted = 0xffff;
    }
    controls.flush();
}

void save_bindings(const Bindings& bindings) {
    activeBindings = bindings;
    namespace fs = std::filesystem;
    const fs::path path = utdc::data_file("user/controls-v2.txt");
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream stream(tmp);
    write_profile(stream, bindings);
    stream.close();
    std::error_code ec;
    if (stream) fs::rename(tmp, path, ec);
    if (!stream || ec)
        std::fprintf(stderr, "Input: controls active for this session only, could not save profile\n");
}

bool allow_event(const void* raw) {
    const auto& e = *static_cast<const SDL_Event*>(raw);
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        return controls.route.accepts(Device::Gamepad);
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (((e.key.mod & SDL_KMOD_ALT) && e.key.key == SDLK_RETURN) || e.key.key == SDLK_F10 ||
            e.key.key == SDLK_F11 || e.key.key == SDLK_F12)
            return true;
        [[fallthrough]];
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        return controls.route.accepts(Device::Keyboard);
    default:
        return true;
    }
}

void note_event(const void* raw) {
    const auto& e = *static_cast<const SDL_Event*>(raw);
    auto& pc = controls.pc;
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        controls.focused = false;
        rumble::stop_preview();
        controls.flush();
        return;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) controls.focused = true;
    if (!allow_event(raw)) return;
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
        (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
         (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) &&
         std::abs(e.gaxis.value) > 19000)) {
        if (controls.keyboard()) controls.pc = {};
        controls.route.intent(Device::Gamepad);
        return;
    }
    // Ignore passive mouse movement and key repeats when choosing a player.
    if ((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
         !((e.key.mod & SDL_KMOD_ALT) && e.key.key == SDLK_RETURN) &&
         e.key.key != SDLK_F10 && e.key.key != SDLK_F11 && e.key.key != SDLK_F12) ||
        e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_WHEEL)
        controls.route.intent(Device::Keyboard);
    if (controls.custom || !controls.keyboard()) return;

    if (e.type == SDL_EVENT_MOUSE_MOTION && capture_requested.load()) {
        pc.motion.add(e.motion.xrel, e.motion.yrel);
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        pc.wheel.add(e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y);
    } else if (e.type == SDL_EVENT_KEY_UP && e.key.scancode > 0 &&
               e.key.scancode < SDL_SCANCODE_COUNT) {
        pc.keys[e.key.scancode].down = false;
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button <= 32) {
        pc.keys[mouse_code(e.button.button)].down = false;
    } else if (!(e.type == SDL_EVENT_KEY_DOWN && (e.key.mod & SDL_KMOD_ALT) &&
                 e.key.key == SDLK_RETURN)) {
        const auto code = input_code(Device::Keyboard, raw);
        if (code > 0) controls.press(code, true);
    }
}

// SDL3 requires window/input mode changes on the event pump thread.
void update_mouse_capture() {
    static SDL_WindowID captured = 0;
    if (!capture_requested.load() && !captured) return;
    SDL_Window* focus = SDL_GetKeyboardFocus();
    const auto desired = capture_requested.load() && focus ? SDL_GetWindowID(focus) : 0u;
    if (captured == desired) return;
    if (captured) {
        if (auto* prev = SDL_GetWindowFromID(captured)) SDL_SetWindowRelativeMouseMode(prev, false);
        captured = 0;
    }
    if (desired && SDL_SetWindowRelativeMouseMode(focus, true)) captured = desired;
}

bool poll(dream::render::vk::Window& window) {
    rumble::set_limit(window.rumble_scale);
    auto& players = controls.players;
    for (auto& player : players) {
        player.sticks = {};
        player.pad = {};
    }
    capture_requested = controls.route.locked && controls.keyboard() &&
                        !controls.custom && !controls.paused() && !window.game_input_blocked();
    if (SDL_IsMainThread()) update_mouse_capture();
    PadPorts::List connected{};
    if (window.gamepad_connected() && !window.capturing()) {
        int count = 0;
        auto* ids = SDL_GetGamepads(&count);
        unsigned n = 0;
        for (int i = 0; ids && i < count && n < connected.size(); ++i) {
            if (controls.test && ids[i] != controls.virtual_id) continue;
            if (SDL_GetGamepadFromID(ids[i])) connected[n++] = ids[i];
        }
        SDL_free(ids);
    }
    const auto previous = controls.pads.devices;
    controls.pads.sync(connected, match_locked());
    for (unsigned port = 0; port < players.size(); ++port) {
        const auto id = controls.pads.devices[port];
        auto& player = players[port];
        if (previous[port] != id) {
            player.motors.bind(id);
            player.shortcut = {};
            player.navigation = {};
            player.wait_neutral = match_locked();
        }
        if (!id) continue;
        SDL_Gamepad* gamepad = SDL_GetGamepadFromID(id);
        if (!gamepad) continue;
        auto& p = player.pad;
        for (unsigned n = 0; n < p.buttons.size(); ++n)
            p.buttons[n] = SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(n));
        p.x = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
        p.y = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY);
        p.rx = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX);
        p.ry = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY);
        p.lt = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
        p.rt = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        p.dual = SDL_GamepadHasAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX) &&
                 SDL_GamepadHasAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY);
        const auto action = player.shortcut.update(id,
            p.buttons[SDL_GAMEPAD_BUTTON_BACK], p.buttons[SDL_GAMEPAD_BUTTON_START], SDL_GetTicks());
        if (action == Shortcut::Action::Quit && controls.route.accepts(Device::Gamepad))
            window.request_close();
    }
    return false;
}

std::uint16_t scripted_buttons(std::uint16_t mask) {
    if (mask == 0xffff) controls.release_script = false;
    if (controls.release_script) return controls.scripted = 0xffff;
    controls.scripted = mask;
    return controls.custom ? 0xffff : mask;
}

namespace {
using Pad = dream::maple::ControllerState;

std::uint16_t pad_buttons(const Player& player) {
    using namespace dream::maple;
    std::uint16_t mask = 0;
    const auto& p = player.pad;
    if (p.buttons[SDL_GAMEPAD_BUTTON_SOUTH]) mask |= kA;
    if (p.buttons[SDL_GAMEPAD_BUTTON_EAST]) mask |= kB;
    if (p.buttons[SDL_GAMEPAD_BUTTON_WEST]) mask |= kX;
    if (p.buttons[SDL_GAMEPAD_BUTTON_NORTH]) mask |= kY;
    if (p.buttons[SDL_GAMEPAD_BUTTON_DPAD_UP]) mask |= kUp;
    if (p.buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN]) mask |= kDown;
    if (p.buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT]) mask |= kLeft;
    if (p.buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT]) mask |= kRight;
    if (p.buttons[SDL_GAMEPAD_BUTTON_START] && !player.shortcut.both) mask |= kStart;
    return mask;
}

// The engine's legacy read_controls() merges keyboard and pad. Diagnostic
// classic mode must still honor the selection made in the frontend.
void classic_pad(Pad& pad, const Player& player) {
    using namespace dream::maple;
    const auto& p = player.pad;
    const auto left = normalize(p.x, p.y, activeBindings.deadzone);
    pad.buttons = static_cast<std::uint16_t>(~pad_buttons(player));
    pad.joy_x = axis_byte(std::max(0.f, -left.x), std::max(0.f, left.x));
    pad.joy_y = axis_byte(std::max(0.f, -left.y), std::max(0.f, left.y));
    pad.ltrigger = trigger_byte(p.lt / 32767.f);
    pad.rtrigger = trigger_byte(p.rt / 32767.f);
}

void menu_pad(Pad& pad, Player& player, bool keyboard) {
    using namespace dream::maple;
    std::uint16_t mask = 0;
    if (keyboard) {
        const auto& pc = controls.pc;
        if (pc.held(SDL_SCANCODE_UP) || pc.held(SDL_SCANCODE_W) || pc.held(wheel_up_code)) mask |= kUp;
        if (pc.held(SDL_SCANCODE_DOWN) || pc.held(SDL_SCANCODE_S) || pc.held(wheel_down_code)) mask |= kDown;
        if (pc.held(SDL_SCANCODE_LEFT) || pc.held(SDL_SCANCODE_A)) mask |= kLeft;
        if (pc.held(SDL_SCANCODE_RIGHT) || pc.held(SDL_SCANCODE_D)) mask |= kRight;
        if (pc.held(SDL_SCANCODE_RETURN) || pc.held(SDL_SCANCODE_KP_ENTER) ||
            pc.held(SDL_SCANCODE_SPACE) || pc.held(mouse_code(SDL_BUTTON_LEFT)))
            mask |= static_cast<std::uint16_t>(menu_open() ? kA : kA | kStart);
        if (pc.held(SDL_SCANCODE_Z)) mask |= kA;
        if (pc.held(SDL_SCANCODE_ESCAPE) || pc.held(SDL_SCANCODE_BACKSPACE) ||
            pc.held(SDL_SCANCODE_X) || pc.held(mouse_code(SDL_BUTTON_RIGHT))) mask |= kB;
    } else {
        mask = pad_buttons(player);
        const auto& p = player.pad;
        pad.joy_x = static_cast<std::uint8_t>((int(p.x) + 32768) / 256);
        pad.joy_y = static_cast<std::uint8_t>((int(p.y) + 32768) / 256);
    }
    pad.buttons = static_cast<std::uint16_t>(~mask);
    navigate(player.navigation, pad);
}

void play_pad(Pad& pad, Player& player, bool keyboard, int deadzone) {
    using namespace dream::maple;
    const auto& p = player.pad;
    const auto& pc = controls.pc;
    const auto held = [&](Action a) { return keyboard ? pc.held(a) : p.held(a); };
    if (keyboard) {
        const float x = float(held(Action::Right)) - float(held(Action::Left));
        const float y = float(held(Action::Backward)) - float(held(Action::Forward));
        const float length = std::max(1.0f, std::hypot(x, y));
        player.sticks.move = {x / length, y / length};
    } else {
        const auto left = normalize(p.x, p.y, deadzone);
        const auto right = normalize(p.rx, p.ry, deadzone);
        player.sticks = p.dual && activeBindings.right_move ? Sticks{right, left} : Sticks{left, right};
    }
    // The standard controller has only ten action channels. The guest
    // aliases prepared above reuse the old strafe buttons for Duck/Scores.
    std::uint16_t mask = 0;
    if (held(Action::Primary)) pad.rtrigger = 255;
    if (held(Action::Secondary)) mask |= kUp;
    if (held(Action::Jump)) pad.ltrigger = 255;
    if (held(Action::Previous)) mask |= kLeft;
    if (held(Action::Next)) mask |= kRight;
    if (held(Action::Lock)) mask |= kDown;
    if (held(Action::Crouch)) mask |= kX;
    if (held(Action::Scores)) mask |= kB;
    if (held(Action::Pause) && !player.shortcut.both) mask |= kStart;
    player.center_held = held(Action::Center);
    pad.buttons = static_cast<std::uint16_t>(~mask);
}
} // namespace

void sample(const dream::render::vk::Window& window,
            const std::array<dream::maple::Controller*, 4>& pads, std::uint64_t frame) {
    controls.frame = frame;
    const auto script = controls.scripted;
    // Keep the closing Accept out of the underlying screen, including the
    // remaining ticks of a scripted press.
    const bool was_custom = controls.custom;
    if (was_custom) utdc::menu_buttons(script);
    const bool blocked = was_custom || window.game_input_blocked();
    const bool paused = menu_open();
    if (paused != controls.was_paused) {
        controls.flush();
        controls.was_paused = paused;
    }
    const bool menu = !match_locked() || paused;
    if (!blocked) controls.poll_wheel();
    for (unsigned port = 0; port < pads.size(); ++port) {
        if (!pads[port]) continue;
        auto& pad = pads[port]->state;
        const Pad previous = pad;
        pad = {};
        auto& player = controls.players[port];
        player.sticks = {};
        player.center_held = false;
        if (blocked || (controls.test && port != 0)) continue;
        // A second attached pad must not leak presses into a solo keyboard
        // match. Other local players keep their own viewport and gamepad.
        if (port && match_locked() && controls.keyboard() && !player.pawn) continue;
        const bool keyboard = !port && controls.keyboard();
        // Observe the idle pad even while the keyboard owns the menu. Its
        // first fresh press may also be the event that selects the pad.
        if (player.wait_neutral) {
            player.wait_neutral = !player.pad.neutral(menu);
            if (!keyboard && player.wait_neutral) continue;
        }
        if (menu) {
            menu_pad(pad, player, keyboard);
        } else {
            player.navigation = {};
            if (keyboard || controls.enabled)
                play_pad(pad, player, keyboard, activeBindings.deadzone);
            else
                classic_pad(pad, player);
        }
        if (!port && script != 0xffff) pad.buttons = script;
        if (!port && utdc::benchmark && frame >= 1900) {
            pad.rtrigger = previous.rtrigger;
            pad.joy_x = previous.joy_x;
            pad.joy_y = previous.joy_y;
        }
    }
    controls.pc.tick();
    if (blocked || menu) controls.pc.motion = {};
    if (controls.test && frame >= 1900 && frame < 1945 && pads[0] && !blocked)
        pads[0]->state.rtrigger = 255;
}
}  // namespace utdc::controls

DC_HOOK_ENTRY(dual_stick) {
    utdc::controls::controls.apply(c, m);
    return false;
}

DC_HOOK_ENTRY(script_feedback) {
    utdc::controls::controls.feedback(m, c.r[4], c.r[5]);
    return false;
}
