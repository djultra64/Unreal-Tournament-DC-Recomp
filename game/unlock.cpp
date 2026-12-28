#include "settings.h"
#include "ram.h"

#include <array>
#include <cstdint>
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include "dreamcomp/hook.h"

namespace {
using Address = std::uint32_t;

bool in_heap(Address p) {
    return (p & 3) == 0 && p >= 0x8c280000u && p < utdc::ramEnd;
}

// The NTSC-U practice menu owns three byte arrays. 0 = open, 1 = tournament
// reward, 2 = SegaNet reward. Keep the original locks for an in-place restore.
class PracticeUnlock final : public dream::host::Extension {
    static constexpr std::array<unsigned, 3> counts{46, 9, 14};
    std::array<Address, 3> tables{};
    std::array<std::uint8_t, counts[0] + counts[1] + counts[2]> saved{};

public:
    const char* name() const override { return "UTDC practice maps"; }

    void on_vblank(dream::System& sys) override {
        apply(sys.memory, utdc::currentSettings.unlock);
    }

    void apply(dream::Memory& m, bool enable) {
        if (!enable && !tables[0]) return;
        const Address menu = m.read32(0x8c27a408u);
        if (!in_heap(menu)) {
            tables = {};
            return;
        }

        std::array<Address, 3> current{};
        decltype(saved) flags{};
        unsigned k = 0;
        for (unsigned i = 0; i < current.size(); ++i) {
            current[i] = m.read32(menu + 0xc4 + i * 4);
            if (!in_heap(current[i])) {
                tables = {};
                return;
            }
            for (unsigned j = 0; j < counts[i]; ++j) {
                flags[k] = m.read8(current[i] + j);
                if (flags[k++] > 2) {
                    tables = {};
                    return;
                }
            }
        }

        // A map load can replace the menu and all three allocations.
        if (tables != current) {
            tables = {};
            if (!enable) return;
            saved = {};
            tables = current;
        }

        k = 0;
        for (unsigned i = 0; i < current.size(); ++i) {
            for (unsigned j = 0; j < counts[i]; ++j, ++k) {
                // The game can reapply just the two SegaNet locks.
                if (enable && flags[k]) {
                    saved[k] = flags[k];
                    m.write8(current[i] + j, 0);
                } else if (!enable && saved[k] && !flags[k]) {
                    m.write8(current[i] + j, saved[k]);
                }
            }
        }
        if (!enable) tables = {};
    }
};
PracticeUnlock practice;
dream::host::Register registerPractice(practice);
}  // namespace

// The console cheat writes all four results to a save slot. Instead, answer
// only the ladder selection menu's two requests for completed positions.
// Save/load, stats and gameplay still read the actual profile.
DC_HOOK_ENTRY(unlock_progress) {
    if (!utdc::currentSettings.unlock) return false;
    constexpr std::array<unsigned, 4> levels{13, 9, 12, 4};  // DM, DOM, CTF, Challenge
    unsigned index;
    if (c.pr == 0x8c18b60au && c.r[5] == 0x8c20ec94u) {
        // Ladder map selector. r9 points to the mode label passed to sprintf.
        const auto mode = c.r[9] - 0x8c20f59cu;
        if (mode % 4 || mode / 4 >= levels.size()) return false;
        index = mode / 4;
    } else {
        // The four GetInt calls in the "?rated" formatter are 32 bytes apart.
        const auto call = c.pr - 0x8c189b64u;
        if (call % 32 || call / 32 >= levels.size() || c.r[5] != 0x8c20e278u)
            return false;
        const auto caller = m.read32(c.r[14] + 96);
        // Before updateLocks reads slot zero, expose the original arrays so
        // legitimate progress is reflected in the next practice snapshot.
        if (caller == 0x8c18a076u && !call && !c.r[13])
            practice.apply(m, false);
        if (caller != 0x8c18af5cu) return false;
        index = call / 32;
    }
    m.write32(c.r[7], levels[index]);
    c.r[0] = 1;
    return true;
}
