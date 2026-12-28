#include "controls.h"

#include <cstdio>
#include <cstdlib>

namespace {
using namespace utdc::controls;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

void travel() {
    const auto frontend = [](const char* url) {
        return frontend_url([&](unsigned i) { return url[i]; });
    };
    check(frontend("menu") && frontend("Menu"), "boot and Exit Game");
    check(frontend("PSX2Entry.unr?rated=?char=0?dif=4?Slot=-1?Name=Brock") &&
          frontend("psx2entry.UNR"), "completed match left the menu locked");
    check(!frontend("") && !frontend("dm-Babylon-dc?numbots=7") &&
          !frontend("PSX2Entry.unreal") && !frontend("MenuMap"),
          "only a frontend destination should release the input lock");
}

void deadzone() {
    check(normalize(0, 0, 0).x == 0, "NaN at centre");
    check(normalize(-32768, 0, 20).x == -1 && normalize(0, 32767, 20).y == 1,
          "full travel should reach both extremes");
    const auto drift = normalize(3500, -3500, 20);
    check(drift.x == 0 && drift.y == 0, "stick drift inside the dead zone");
    const auto just_outside = normalize(4700, -4700, 20);
    check(just_outside.x > 0 && just_outside.x < 0.01f && just_outside.y < 0,
          "radial dead zone lost fine diagonal movement");
    const auto corner = normalize(32767, -32768, 20);
    check(std::abs(std::hypot(corner.x, corner.y) - 1.0f) < 1e-6f && corner.x == -corner.y,
          "diagonal should be clamped without changing its direction");
    float previous = 0;
    for (int i = 6554; i <= 32767; i += 300) {
        const float x = normalize(static_cast<std::int16_t>(i), 0, 20).x;
        check(x > previous, "current stick position must retain analog precision");
        previous = x;
    }
}

void simultaneous() {
    const Sticks s{{-0.25f, -0.50f}, {0.75f, 0.50f}};
    check(axes(s, 1, false) == std::array{-75.0f, 150.0f, 112.5f, -35.0f},
          "four independent movement and look axes");
    check(axes(s, 1, true) == std::array{-75.0f, 150.0f, 112.5f, 35.0f},
          "invert only the vertical look axis");
    check(axes({}, 1, false) == std::array<float, 4>{}, "axes latched after release");
    for (float hz : {30.0f, 60.0f, 120.0f, 144.0f}) {
        const auto v = axes(s, 1 / hz, false);
        for (unsigned i = 0; i < v.size(); ++i)
            check(std::abs(v[i] * hz - axes(s, 1, false)[i]) < 1e-4f,
                  "axis strength depends on the refresh rate");
    }
}

void navigation() {
    using enum MenuNavigation::Direction;
    MenuNavigation nav;
    for (int i = 0; i < 90; ++i)
        check(nav.step(0, -90, None) == None, "movement leaked on opening the menu");
    check(nav.step(0, 0, None) == None && nav.step(-10, 40, None) == None,
          "stick drift navigated the menu");
    for (int i = 0; i < 90; ++i)
        check(nav.step(70, 88, None) == (i < 3 ? Down : None),
              "held diagonal must emit one short direction");
    check(nav.step(0, 25, None) == None && nav.step(0, 98, None) == None,
          "crossing the press threshold twice must not repeat");
    check(nav.step(0, 0, None) == None, "neutral must release");
    for (int i = 0; i < 90; ++i)
        check(nav.step(0, -128, Left) == (i < 3 ? Left : None),
              "overlapping D-pad and analog mapped inputs navigated twice");
    for (int i = 0; i < 10; ++i)
        check(nav.step(32, -37, None) == None, "idle stick drift");
    check(nav.step(32, -37, Right) == Right, "D-pad blocked by stick drift");
    for (int i = 0; i < 5; ++i) nav.step(90, 0, None);
    check(nav.step(90, 0, Up) == Up, "D-pad blocked by analog");
    for (int i = 0; i < 4; ++i) nav.step(0, 0, None);
    check(nav.step(95, 30, None) == Right, "new deflection after release ignored");
}

void routing() {
    PadPorts ports;
    ports.sync({1,2,3}, false);
    ports.sync({2,3}, true);
    check(ports.devices == PadPorts::List{0,2,3} && ports.reserved == 3,
          "disconnecting P1 displaced the remaining players");
    ports.sync({3,2}, true);
    check(ports.devices == PadPorts::List{0,2,3}, "reordering pads changed the motor destinations");
    ports.sync({4,3,2}, true);
    check(ports.devices == PadPorts::List{4,2,3},
          "a new device must use the vacant port");
    ports.sync({}, true);
    check(ports.reserved == 3 && ports.devices == PadPorts::List{}, "unplugging all pads freed the ports");
    ports.sync({5}, false);
    check(ports.reserved == 1 && ports.devices == PadPorts::List{5},
          "frontend should resume ordinary connection order");
}

void center_view() {
    // The easing in PlayerPawn.PlayerWalking.PlayerMove, for a one-tick tap.
    for (float hz : {12.0f, 30.0f, 60.0f, 144.0f, 240.0f})
        for (float start : {18000.0f, -16384.0f, 1500.0f}) {
            CenterView view;
            float pitch = start, time = 0;
            for (bool held = true; view.step(held, 1 / hz); held = false) {
                pitch *= 1 - 12 * std::min(0.0833f, 1 / hz);
                if (std::abs(pitch) < 1000) pitch = 0;
                time += 1 / hz;
                check(time < 0.4f, "tap latched the view");
            }
            check(pitch == 0, "tap left the view tilted");
        }
    CenterView view;
    for (int i = 0; i < 60; ++i) check(view.step(true, 1 / 60.0f), "held key released early");
    check(!view.step(false, 1 / 60.0f) && !view.step(false, 1 / 60.0f), "release after a long hold");
}

void wheel_and_mouse() {
    Wheel wheel;
    wheel.add(0.4f);
    check(!wheel.take(), "fractional wheel jitter");
    wheel.add(0.6f);
    check(wheel.take() == 1, "missing full step");
    wheel.add(-2.25f);
    wheel.add(1.25f);
    int steps = 0;
    for (int t = 0; t < 40; ++t)
        if (int dir = wheel.take()) {
            check(dir == (steps == 2 ? 1 : -1), "wheel order");
            ++steps;
        }
    check(steps == 3, "fast wheel notches merged");
    wheel.add(0.8f);
    wheel.add(-0.8f);
    check(!wheel.take(), "opposing fractional steps");
    MouseMotion motion;
    motion.add(100, 100);
    check(motion.consume().x == 0, "load motion moved the camera");
    motion.add(5, -2);
    motion.add(8, 3);
    const auto delta = motion.consume();
    check(delta.x == 13 && delta.y == 1 && motion.consume().x == 0, "lost or duplicate mouse motion");
}

void shortcuts() {
    using enum Shortcut::Action;
    Shortcut s;
    check(s.update(1, true, false, 100) == None && s.update(1, false, false, 200) == None,
          "tapping Back must not open a separate menu");
    check(s.update(1, true, true, 300) == None && s.update(1, true, true, 1499) == None,
          "an accidental chord should not exit");
    check(s.update(1, true, false, 1501) == None && s.update(1, false, false, 1502) == None,
          "cancelled chord should not open bindings");
    check(s.update(1, true, true, 1600) == None && s.update(2, true, true, 3000) == None,
          "hotplug must reset chord timer");
    check(s.update(2, true, true, 4200) == Quit, "hold Start + Back for 1.2 s to exit");
}
}  // namespace

static void test_route() {
    using namespace utdc::controls;
    MatchRoute route;
    route.intent(Device::Gamepad);
    route.intent(Device::Keyboard);
    route.start(Device::Gamepad);
    check(route.locked && route.accepts(Device::Keyboard) && !route.accepts(Device::Gamepad),
          "match must use last menu device");
    route.intent(Device::Gamepad);
    route.start(Device::Gamepad);
    check(route.selected == Device::Keyboard, "other events changed the locked device");
    route.leave();
    route.intent(Device::Gamepad);
    route.start(Device::Keyboard);
    check(route.accepts(Device::Gamepad) && !route.accepts(Device::Keyboard), "controller lock");
    MatchRoute quick;
    quick.start(Device::Keyboard);
    check(quick.locked && quick.selected == Device::Keyboard, "quick play fallback");
    const auto a = mouse_axes(160, -35, 100, false);
    const auto b = mouse_axes(80, -17.5f, 200, true);
    check(a.x > 0 && a.y > 0 && a.x == b.x && a.y == -b.y, "mouse sensitivity and inversion");
}

int main() {
    test_route();
    travel();
    deadzone();
    simultaneous();
    navigation();
    shortcuts();
    routing();
    wheel_and_mouse();
    center_view();
}
