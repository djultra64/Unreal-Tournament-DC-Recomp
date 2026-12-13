#pragma once

#include "dream/runtime/gdrom/disc.h"

#include <array>
#include <cstdint>
#include <cstdio>

namespace utdc {

// NTSC-U uses GD-ROM PLAY by track. Disc::read_raw normalizes both CHD
// and GDI audio to signed little-endian CD-DA. One 2352-byte sector yields
// exactly 588 stereo frames at AICA's 44.1 kHz, independent of video timing.
class Cdda {
    dream::gdrom::Disc* source = nullptr;
    const dream::gdrom::Track* track = nullptr;
    unsigned lba = 0, offset = 0, repeats = 0;
    bool paused = false;
    std::array<std::uint8_t, 2352> sector{};

    std::int16_t channel() {
        const auto lo = sector[offset++];
        const auto hi = sector[offset++];
        return static_cast<std::int16_t>(lo | (hi << 8));
    }

public:
    void stop() {
        source = nullptr;
        track = nullptr;
        paused = false;
    }
    void pause(bool value) { paused = value; }
    bool playing() const { return track && !paused; }

    void play(dream::gdrom::Disc* disc, unsigned number, unsigned loops) {
        stop();
        if (!disc)
            return;
        for (const auto& t : disc->tracks()) {
            if (t.number != number || t.data || !t.sectors || t.sector_size != sector.size())
                continue;
            source = disc;
            track = &t;
            lba = t.lba;
            offset = 0;
            repeats = loops & 15u;
            std::printf("CDDA: playing track %u (%u sectors)\n", t.number, t.sectors);
            return;
        }
    }

    void sample(std::int16_t& left, std::int16_t& right) {
        left = right = 0;
        if (!playing())
            return;
        if (!offset && !source->read_raw(lba, sector.data())) {
            std::fprintf(stderr, "CDDA: cannot read track %u sector %u\n", track->number, lba);
            stop();
            return;
        }
        left = channel();
        right = channel();
        if (offset == sector.size()) {
            offset = 0;
            if (++lba == track->end_lba()) {
                if (!repeats) {
                    stop();
                    return;
                }
                if (repeats != 15)
                    --repeats;
                lba = track->lba;
            }
        }
    }
};

// Like the single active BIOS, this stream belongs to the guest thread.
// The AICA mixer consumes it there, before audio reaches the host queue.
inline Cdda cdda;

}  // namespace utdc
