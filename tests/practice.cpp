// Exercise the actual hook with the NTSC-U Practice setup caller's stack.
#include "settings.h"
#include "dream/runtime/host_ext.h"
#include <array>
#include "dream/runtime/system.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

namespace dream::gen {
bool dream_hook_entry_practice_bots(sh4::Ctx&, Memory&);
bool dream_hook_entry_unlock_progress(sh4::Ctx&, Memory&);
}

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

int main() {
    auto sys = std::make_unique<dream::System>();
    auto& c = sys->ctx;
    auto& m = sys->memory;
    constexpr unsigned frame = 0x8cfff800u;
    c.pr = 0x8c18bc3cu;
    c.r[5] = 0x8c20efa4u; // "numbots"
    c.r[6] = c.r[14] = frame;
    auto setup = [&](unsigned local, int requested, unsigned limit, char initial) {
        m.write32(frame + 32, local);
        m.write32(frame + 28, 4 - local);
        m.write8(frame, static_cast<unsigned char>('4' - local));
        m.write8(frame + 1, 0);
        utdc::currentSettings.bots = requested;
        check(!dream::gen::dream_hook_entry_practice_bots(c, m), "must still run the guest setter");
        check(m.read32(frame + 28) == limit, "incorrect upper limit for practice");
        check(m.read8(frame) == initial && !m.read8(frame + 1), "incorrect initial count");
        check(m.read32(frame + 32) == local, "changed the local players");
    };
    setup(1, -1, 7, '3');
    setup(1, 7, 7, '7');
    setup(1, 0, 7, '0');
    setup(2, 7, 6, '6');
    setup(3, 7, 5, '5');
    setup(4, 7, 4, '4');
    setup(2, 2, 6, '2');
    c.pr = 0x8c18bc40u;
    setup(1, 7, 3, '3');
    c.pr = 0x8c18bc3cu;
    c.r[5] = 0x8c20f070u;
    setup(1, 7, 3, '3');

    // Exercise the extension across a SegaNet refresh and an on/off cycle.
    constexpr unsigned menu = 0x8c300000u;
    constexpr std::array<unsigned, 3> lengths{46, 9, 14};
    m.write32(0x8c27a408u, menu);
    for (unsigned i = 0; i < lengths.size(); ++i) {
        const auto addr = menu + 0x400 + i * 0x100;
        m.write32(menu + 0xc4 + i * 4, addr);
        for (unsigned j = 0; j < lengths[i]; ++j)
            m.write8(addr + j, j % 3);
    }
    auto tick = [&](bool open) {
        utdc::currentSettings.unlock = open;
        for (auto* ext : dream::host::extensions()) ext->on_vblank(*sys);
        for (unsigned i = 0; i < lengths.size(); ++i)
            for (unsigned j = 0; j < lengths[i]; ++j)
                check(m.read8(menu + 0x400 + i * 0x100 + j) == (open ? 0 : j % 3),
                      "map lock not applied or restored");
    };
    tick(false);
    tick(true);
    m.write8(menu + 0x402, 2);
    tick(true);
    tick(false);

    c.pr = 0x8c18b60au;
    c.r[5] = 0x8c20ec94u;
    c.r[7] = frame + 64;
    c.r[9] = 0x8c20f59cu;
    auto progress = [&] { return dream::gen::dream_hook_entry_unlock_progress(c, m); };
    check(!progress(), "inactive tournament unlock");
    utdc::currentSettings.unlock = true;
    for (unsigned length : {13u, 9u, 12u, 4u}) {
        check(progress() && m.read32(c.r[7]) == length && c.r[0] == 1, "ladder size");
        c.r[9] += 4;
    }
    check(!progress(), "unrelated ladder");
    c.pr = 0x8c189b64u;
    c.r[5] = 0x8c20e278u;
    m.write32(frame + 96, 0x8c18a076u);
    check(!progress(), "must use actual progress to refresh locks");
    m.write32(frame + 96, 0x8c18af5cu);
    check(progress() && m.read32(c.r[7]) == 13, "tournament categories");
}
