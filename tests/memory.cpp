// Run the game's own allocator, from UTDC.BIN, on the memory the port gives it.
// The original ran out of its 13 MB in long matches and carried on with address
// zero: two draw lists shared it and the game jumped into the middle of a vertex.
#include "ram.h"
#include "dream/runtime/system.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

namespace dream::gen {
void dream_hook_exit_heap_init(sh4::Ctx&, Memory&);
void dream_hook_exit_heap_alloc(sh4::Ctx&, Memory&);
}

namespace {
using Address = std::uint32_t;
constexpr Address init = 0x8c0163fcu, alloc = 0x8c0164deu, release = 0x8c0165acu, measure = 0x8c01645au,
                  unused = 0x8c271a00u, back = 0x8c00fff0u, scratch = 0x8cff0000u;
constexpr unsigned MB = 1u << 20;
}  // namespace

static void check(bool ok, const char* message) {
    if (ok) return;
    std::fprintf(stderr, "%s\n", message);
    std::exit(EXIT_FAILURE);
}

int main(int argc, char** argv) {
    check(argc == 2, "usage: memory UTDC.BIN");
    std::ifstream file(argv[1], std::ios::binary);
    const std::vector<char> code{std::istreambuf_iterator<char>(file), {}};
    check(code.size() > MB, "cannot read UTDC.BIN");
    auto sys = std::make_unique<dream::System>();
    sys->install();
    auto& m = sys->memory;
    auto& c = sys->ctx;

    // The console repeats its 16 MB four times in this area. Here it is all RAM,
    // under every alias and with or without the inlined access.
    for (bool inlined : {true, false}) {
        if (!inlined) m.fast_ram = nullptr, m.fast_stores = false;
        for (Address offset : {0x345678u, 0xfffffcu}) {
            for (unsigned i = 0; i < 4; ++i) m.write32(0x8c000000u + i * 16 * MB + offset, i + 7 + inlined);
            for (unsigned i = 0; i < 4; ++i)
                for (Address alias : {0x0c000000u, 0x8c000000u, 0xac000000u})
                    check(m.read32(alias + i * 16 * MB + offset) == i + 7 + inlined, "RAM repeats itself");
        }
    }
    m.refresh_fast_path();
    check(utdc::ramEnd == 0x8c000000u + dream::mem::DcMemory::kRamSize, "RAM and its limit differ");

    std::copy(code.begin(), code.end(), reinterpret_cast<char*>(m.ram() + 0x10000));
    // GMalloc, as the static constructor of FMallocDC leaves it.
    m.write32(0x8c218ae4u, 0x8c2892d0u);
    m.write32(0x8c258344u, 0x8c218ae4u);
    const auto run = [&](Address f, Address a, Address b = 0) {
        c.r[4] = a;
        c.r[5] = b;
        c.r[15] = scratch;
        c.pr = back;
        dream::sh4::call_indirect(c, m, f);
        return c.r[0];
    };
    // The callers go on with their own registers after either function returns.
    const auto hook = [&](auto f) {
        for (unsigned i = 8; i < 15; ++i) c.r[i] = 0x1000 + i;
        f(c, m);
        for (unsigned i = 8; i < 15; ++i) check(c.r[i] == 0x1000 + i, "changed a saved register");
        check(c.pr == back && c.r[15] == scratch, "changed the return address or the stack");
        return c.r[0];
    };
    const auto free_bytes = [&] {
        run(measure, scratch + 16, scratch + 20);
        return std::array{m.read32(scratch + 16), m.read32(scratch + 20)};
    };
    const auto get = [&](unsigned bytes) {
        run(alloc, bytes);
        return hook(dream::gen::dream_hook_exit_heap_alloc);
    };

    run(init, 0x8c312cc0u, 0xcca340u);
    check(free_bytes()[0] < 14 * MB, "the original heap");
    hook(dream::gen::dream_hook_exit_heap_init);
    const auto fresh = free_bytes();
    check(fresh[0] > 60 * MB && fresh[1] > 47 * MB, "the heap did not grow");

    // Fill it. Every block is inside RAM, clear of the image and the stack.
    std::vector<Address> blocks;
    while (const auto p = get(256 * 1024)) {
        check(p % 32 == 0 && p >= 0x8c312cc0u && p + 256 * 1024 <= utdc::ramEnd &&
              (p + 256 * 1024 <= 0x8cfdd000u || p >= 0x8d000000u), "a block outside the heap");
        for (Address q : {p, p + 256 * 1024 - 4}) m.write32(q, p);
        blocks.push_back(p);
    }
    check(blocks.size() > 230, "too few blocks");
    for (const auto p : blocks) check(m.read32(p) == p && m.read32(p + 256 * 1024 - 4) == p, "two blocks overlap");

    // Memory the renderer has set aside goes back when nothing else is left.
    // Never from an interrupt: the game may be halfway through that list.
    std::sort(blocks.begin(), blocks.end());
    m.write32(unused, blocks[10]);
    m.write32(blocks[10], blocks[11]);
    m.write32(blocks[11], 0);
    sys->nesting = 1;
    check(!get(300 * 1024) && m.read32(unused) == blocks[10], "reclaimed in an interrupt");
    sys->nesting = 0;
    const auto p = get(300 * 1024);
    check(p == blocks[10] || p == blocks[11] || (p > blocks[10] && p < blocks[12]), "did not reclaim memory");
    check(!m.read32(unused), "kept a block it gave back");
    check(!get(16 * MB), "found memory that is in use");

    blocks.erase(blocks.begin() + 10, blocks.begin() + 12);
    blocks.push_back(p);
    for (const auto b : blocks) run(release, b);
    check(free_bytes() == fresh, "the heap did not come back whole");
    return 0;
}
