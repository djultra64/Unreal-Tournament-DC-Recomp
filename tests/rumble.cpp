#include "rumble.h"
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>
#include <utility>

using namespace utdc::rumble;
namespace {
void check(bool ok, const char* label) {
    if (ok) return;
    std::fprintf(stderr, "Rumble: %s\n", label);
    std::exit(1);
}

struct Pad {
    Uint16 low{}, high{};
    unsigned starts{};
    PadId id{};
    SDL_Gamepad* pad{};
    Pad() {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.userdata = this;
        desc.Rumble = [](void* user, Uint16 left, Uint16 right) {
            auto& p = *static_cast<Pad*>(user);
            p.low = left;
            p.high = right;
            if (left || right) ++p.starts;
            return true;
        };
        id = SDL_AttachVirtualJoystick(&desc);
        pad = SDL_OpenGamepad(id);
        check(pad, "virtual controller");
    }
    ~Pad() {
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
    }
};

void shots() {
    auto shot_for = [](std::string_view weapon, std::string_view event) {
        return recoil(weapon, script_event(event));
    };
    std::set<std::pair<int,int>> distinct;
    const char* shots[][2] = {
        {"Enforcer","PlayFiring"}, {"ImpactHammer","PlayFiring"}, {"PulseGun","ProjectileFire"},
        {"Minigun2","TraceFire"}, {"UT_FlakCannon","PlayFiring"}, {"UT_Eightball","PlayRFiring"},
        {"SniperRifle","TraceFire"}, {"ShockRifle","TraceFire"}, {"Ripper","ProjectileFire"},
        {"UT_BioRifle","ProjectileFire"}, {"WarHeadLauncher","ProjectileFire"},
        {"ChainSaw","Slash"}, {"Translocator","ThrowTarget"}, {"SuperShockRifle","TraceFire"}
    };
    for (const auto& pair : shots) {
        const auto p = shot_for(pair[0],pair[1]);
        check(p.kind == Kind::Shot && p.ms > 0 && p.ms < 400, pair[0]);
        check(distinct.emplace(p.low,p.high).second, "weapon recoil indistinguishable");
        for (auto* action : {"Fire","AltFire","ClientFire","PlaySelect","Reload","SwitchPriority"})
            check(shot_for(pair[0],action).kind == Kind::None, "input, reload or equip produced recoil");
    }
    check(shot_for("SniperRifle","PlayAltFiring").kind == Kind::None, "sniper zoom");
    check(shot_for("UT_Eightball","UseAmmo").kind == Kind::None, "loading a rocket");
    check(shot_for("Enforcer","PlayRepeatFiring").kind == Kind::Shot, "rapid Enforcer");
    check(shot_for("ShockRifle","ProjectileFire").kind == Kind::Shot, "secondary shock ball");
    check(shot_for("ImpactHammer","TraceAltFire").kind == Kind::Shot, "hammer secondary");
    check(shot_for("TMale2Bot","PlayFiring").kind == Kind::None, "non-weapon");
}

void events() {
    const auto small = hit(4), big = hit(75);
    check(small.low > 0 && small.low < big.low && small.high < big.high && small.ms < big.ms,
          "damage should scale both motors and duration");
    check(hit(0).kind == Kind::None && hit(-3).kind == Kind::None &&
          hit(std::numeric_limits<float>::quiet_NaN()).kind == Kind::None, "healing or invalid damage");
    const auto near = blast(75,220,36), far = blast(75,220,390);
    check(near.low > far.low && far.low > 0 && near.tail_ms, "distance falloff");
    check(blast(75,220,2000).kind == Kind::None && blast(0,220,10).kind == Kind::None &&
          blast(75,0,10).kind == Kind::None, "distant or invalid blast");

    Pad one, two;
    Track a, b;
    a.bind(one.id);
    b.bind(two.id);
    const auto shot = recoil("Enforcer",Event::PlayFiring);
    a.play(shot, 100, 1);
    check(one.low && one.high && !two.starts, "wrong controller");
    a.play(big, 100, 2);
    const auto hit_high = one.high;
    a.play(small, 100, 3);
    check(one.high == hit_high && one.starts == 2, "a weaker hit cut the impact short");
    a.play(shot, 100, 3);
    a.native(0.f, 0, 100, 10);
    check(one.high == hit_high && one.starts == 2, "recoil or guest stop cut a hit short");
    a.play(death(), 100, 24);
    const auto death_low = one.low;
    a.play(near, 100, 33);
    a.native(1.f,233,100,35);
    check(one.low == death_low && one.starts == 3, "weaker event interrupted death");
    a.tick(24 + death().ms);
    check(one.low && one.low < death_low && one.low > one.high, "death aftershock");
    a.stop();
    check(!one.low && !one.high, "pause must stop both motors");
    b.play(near,100,1000);
    check(two.low && !one.low, "explosion routed to wrong player");
    const auto blast_low = two.low;
    b.play(far,100,1001);
    check(two.low == blast_low, "a distant blast masked a nearby one");
    b.bind(0);
    b.bind(one.id);
    b.tick(1000 + near.ms);
    check(!one.low && !two.low, "hotplug transferred the old effect");
    a.native(0.5f, 160, 100, 1500);
    check(one.low && one.low == one.high, "native Jump Pack fallback");
    a.native(0.f, 0, 100, 1501);
    check(!one.low && !one.high, "native Jump Pack stop");
    a.play(near, 100, 1600);
    a.play(small, 100, 1610);
    check(one.low == blast_low && one.high, "direct blast impact");
    a.tick(1610 + small.ms);
    check(one.low && !one.high, "hit discarded the explosion tail");
    a.tick(1610 + small.ms + near.tail_ms);
    check(!one.low && !one.high, "explosion did not end");
    a.play(shot,50,2000);
    auto half = one.low;
    a.stop();
    set_limit(0.5f);
    a.play(shot,100,3000);
    check(one.low == half && half > 0, "intensity and launch scaling differ");
    a.stop();
    a.play(shot,0,4000);
    check(!one.low, "zero menu intensity");
    set_limit(0);
    a.play(shot,100,5000);
    preview(one.id,100);
    check(!one.low, "launch mute must cover preview and gameplay");
    set_limit(1);
}
}

int main() {
    check(SDL_Init(SDL_INIT_GAMEPAD), "SDL initialization");
    shots();
    events();
    SDL_Quit();
}
