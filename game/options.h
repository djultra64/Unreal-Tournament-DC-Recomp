#pragma once
#include <algorithm>
#include "settings.h"
#include "native_menu.h"
#include "bindings.h"

namespace utdc::native {
struct Editor {
    Screen screen{};
    Settings settings;
    controls::Bindings bindings;
    Page page = Page::None;
    int row = 0, first = 0;
    bool capture = false;
    const char* test_hint = nullptr;
    std::uint64_t test_until = 0;
    controls::Device device() const {
        return page == Page::Pad ? controls::Device::Gamepad : controls::Device::Keyboard;
    }
    int actions() const { return page == Page::Video ? 0 : controls::action_count(device()); }
    int rows() const { return page == Page::Video ? 8 : actions() + (page == Page::Pad ? 8 : 4); }
    bool strength_row(int i) const { return page == Page::Pad && i == actions()+5; }
    bool test_row(int i) const { return page == Page::Pad && i == actions()+6; }
    static constexpr int visible = 10;
    void reveal() {
        if (row < rows())
            first = std::clamp(first, std::max(0, row-visible+1), row);
    }
    bool can_capture() const {
        return !controls::match_locked() || (device() == controls::method() &&
                (page != Page::Pad || currentSettings.dual));
    }
    int step() const { return page == Page::Video ? 33 : 28; }
    int top() const { return page == Page::Video ? 98 : 84; }
    void draw(dream::render::Frame& frame, Screen shown) const;
};
} // namespace utdc::native
