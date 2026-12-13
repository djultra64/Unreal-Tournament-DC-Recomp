// Exercise the real GD-ROM syscall path and AICA mixer with generated CD samples.
#include "dream/runtime/aica/mixer.h"
#include "dream/runtime/hle/bios.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {
void check(bool ok, const char* msg) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", msg);
        std::exit(EXIT_FAILURE);
    }
}

class TestDisc : public dream::gdrom::Disc {
public:
    TestDisc() {
        tracks_ = {{3, 45000, 2, 2352, true}, {8, 45002, 1, 2352, false},
                   {17, 45003, 1, 2352, false}, {18, 45004, 1, 2352, false}};
        finish_tracks();
    }
    bool read_raw(std::uint32_t lba, std::uint8_t* out) override {
        check(lba >= 45002 && lba <= 45004, "CDDA read a data track or outside the disc");
        if (lba == 45004)
            return false;
        for (unsigned n = 0; n < 588; ++n) {
            const unsigned left = (lba == 45002 ? 1000 : 2000) + n;
            out[4 * n] = static_cast<std::uint8_t>(left);
            out[4 * n + 1] = static_cast<std::uint8_t>(left >> 8);
            out[4 * n + 2] = 0x00;
            out[4 * n + 3] = 0xf0;
        }
        return true;
    }
};
}  // namespace

int main() {
    auto sys = std::make_unique<dream::System>();
    auto& m = sys->memory;
    TestDisc disc;
    dream::hle::Bios bios(*sys);
    bios.attach_disc(&disc);
    bios.install();
    auto& c = sys->ctx;
    auto command = [&](std::uint32_t op, std::uint32_t track = 0, std::uint32_t repeats = 0) {
        constexpr unsigned args = 0x8c010100;
        c.r[6] = 0;
        c.r[7] = 0; // REQ_CMD
        c.r[4] = op;
        c.r[5] = args;
        m.write32(args, track);
        m.write32(args + 4, track);
        m.write32(args + 8, repeats);
        bios.sys_gdrom(c, m);
        const auto id = c.r[0];
        c.r[7] = 2; // EXEC_SERVER
        bios.sys_gdrom(c, m);
        c.r[7] = 1; // GET_CMD_STAT
        c.r[4] = id;
        c.r[5] = 0;
        bios.sys_gdrom(c, m);
        check(c.r[0] == dream::hle::GDC_COMPLETE, "CD command did not complete");
    };

    alignas(4) std::array<std::uint8_t, 0x8000> regs{};
    dream::aica::Mixer mixer(regs.data(), m.aram());
    regs[0x2800] = 15; // Master volume
    regs[0x2040] = 31;
    regs[0x2044] = 15;
    regs[0x2041] = regs[0x2045] = 15;
    auto expect = [&](int left, int right, const char* msg) {
        std::int16_t l, r;
        mixer.sample(l, r);
        check(l == left && r == right, msg);
    };
    command(20, 17, 15);
    expect(2000, -4096, "PLAY failed to send signed stereo CD audio through AICA");
    command(22);
    expect(0, 0, "PAUSE failed");
    command(23);
    expect(2001, -4096, "RELEASE lost the CD position");
    regs[0x2041] = regs[0x2045] = 0;
    expect(0, 0, "AICA CD volume did not mute music");
    regs[0x2041] = regs[0x2045] = 15;
    for (int n = 3; n < 588; ++n)
        expect(2000 + n, -4096, "wrong CD sample clock");
    expect(2000, -4096, "UT loop crossed into another track");
    command(20, 8);
    for (int n = 0; n < 588; ++n)
        expect(1000 + n, -4096, "map music did not replace menu music");
    expect(0, 0, "one-shot continued after its last sample");
    command(20, 3);
    expect(0, 0, "data track played as audio");
    command(20, 18);
    expect(0, 0, "unreadable sector repeated stale audio");
    command(20, 17, 15);
    command(33);
    expect(0, 0, "STOP failed");
}
