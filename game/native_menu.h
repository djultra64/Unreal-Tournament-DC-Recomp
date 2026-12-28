#pragma once
#include <cstdint>
#include "ram.h"
#include "dream/runtime/system.h"

namespace utdc::native {
using Address = std::uint32_t;

// NTSC-U menu stack. A menu owns a list of (element, next) pairs and the
// current element. The element's condition gates both navigation and colour.
constexpr Address rootSlot = 0x8c27a408u;
constexpr Address mainMenu = 0x8c2102d4u, browserAction = 0x8c2103d8u;
constexpr std::uint16_t homepageId = 0xbcb;
constexpr Address options = 0x8c211d20u, controller = 0x8c211f14u;
constexpr Address menuClass = 0x8c212828u, buttonClass = 0x8c20d324u;
constexpr Address keyboardAction = 0x8c211d98u, mouseAction = 0x8c211dbcu;
constexpr Address presetAction = 0x8c211f34u;
constexpr std::uint16_t keyboardId = 0x7dd, videoId = 0x7e0, presetId = 0x7d9;

// Reuse a stock "set:toolTip:190" action as a message on these
// buttons only. The interpreter keeps the normal focus, press sound and
// navigation. No injected strings, stack changes or guest allocations.
constexpr Address activate = 0x8c210318u;
enum class Page { None, Video, Pad, Keys, Quit };
inline Page requested = Page::None;

inline bool heap(Address a) {
    return !(a & 3) && a >= 0x8c280000u && a <= utdc::ramEnd - 256;
}

struct Screen {
    Address page{}, name{};
    std::uint16_t selected{};
    bool operator==(const Screen&) const = default;
};

inline Screen current(dream::Memory& m) {
    const auto root = m.read32(rootSlot);
    if (!heap(root)) return {};
    const auto page = m.read32(root + 16);
    if (!heap(page) || m.read32(page + 40) != menuClass) return {};
    const auto row = m.read32(page + 68);
    const std::uint16_t selected = heap(row) && m.read32(row + 36) == page ? m.read16(row + 32) : 0;
    return {page, m.read32(page + 44), selected};
}

inline Page destination(const Screen& screen) {
    if (screen.name == mainMenu && screen.selected == homepageId) return Page::Quit;
    if (screen.name == options) {
        if (screen.selected == keyboardId) return Page::Keys;
        if (screen.selected == videoId) return Page::Video;
    }
    if (screen.name == controller && screen.selected == presetId) return Page::Pad;
    return Page::None;
}

inline void connect(dream::Memory& m, const Screen& screen) {
    if (screen.name != options && screen.name != controller && screen.name != mainMenu) return;
    auto node = m.read32(screen.page + 72);
    for (unsigned count = 0; count < 48 && heap(node); ++count) {
        const auto item = m.read32(node);
        node = m.read32(node + 4);
        if (!heap(item) || m.read32(item + 36) != screen.page ||
            m.read32(item + 40) != buttonClass) continue;
        const auto id = m.read16(item + 32);
        const auto target = destination({screen.page, screen.name, id});
        if (target == Page::None) continue;
        const auto command = m.read32(item + 52);
        const auto expected = target == Page::Keys ? keyboardAction :
                              target == Page::Video ? mouseAction :
                              target == Page::Quit ? browserAction : presetAction;
        if (command != expected) continue;
        // The console checked for a physical Maple keyboard or mouse.
        // Our two desktop entries are always usable from a controller.
        for (Address label : {item, m.read32(item + 44), m.read32(item + 48)})
            if (heap(label) && m.read32(label + 36) == screen.page)
                m.write16(label + 34, 0);
        m.write32(item + 52, activate);
    }
}

inline bool command(dream::Memory& m, Address root, Address key, Address value) {
    if (!heap(key) || !heap(value) || m.read32(value) != 0x00303931u ||
        m.read32(key) != 0x6c6f6f74u || m.read32(key + 4) != 0x00706954u ||
        root != m.read32(rootSlot)) return false;
    const auto screen = current(m);
    const auto dest = destination(screen);
    if (dest == Page::None || m.read32(m.read32(screen.page + 68) + 52) != activate)
        return false;
    requested = dest;
    return true;
}
} // namespace utdc::native
