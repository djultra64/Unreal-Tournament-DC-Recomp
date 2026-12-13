#include "settings.h"
#include "native_menu.h"
#include "dreamcomp/hook.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>

// NTSC-U builds the Practice setup screen by passing the initial "numbots"
// string to its console variable setter. The same stack frame holds the
// maximum for the original spinner and the number of local players.
DC_HOOK_ENTRY(practice_bots) {
    if (c.pr == 0x8c1a0d28u && utdc::native::command(m, c.r[4], c.r[5], c.r[6])) {
        c.r[0] = 1;
        return true;
    }
    const auto frame = c.r[14];
    if (c.pr != 0x8c18bc3cu || c.r[5] != 0x8c20efa4u || c.r[6] != frame)
        return false;
    const auto players = m.read32(frame + 32);
    if (players < 1 || players > 4 || m.read8(frame) < '0' ||
        m.read8(frame) > '7' || m.read8(frame + 1) != 0)
        return false;

    // Use the game's own eight-player bonus limit, without awarding the
    // bonus or changing tournament, network or save data.
    const auto limit = 8u - players;
    m.write32(frame + 28, limit);
    const int bots = utdc::currentSettings.bots;
    if (bots >= 0)
        m.write8(frame, static_cast<std::uint8_t>('0' + std::min(unsigned(bots), limit)));
    std::printf("Practice: %u local, %c bots, limit %u bots\n", players, m.read8(frame), limit);
    return false;
}
