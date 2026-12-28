// More memory for the game's heap, and what to do if it still runs out.
//
// The renderer keeps its scratch blocks in FMemStack, 8c161320, and only grows:
// a block it is done with waits on a list for a request it can hold, and larger
// ones come from the heap. With explosions and a full match that took most of
// the original's 13 MB. Then its allocator returned zero, nobody looked, and
// two draw lists were written over each other at address zero.
#include "ram.h"
#include "utdc.h"
#include "dream/runtime/sh4/abi.h"
#include "dreamcomp/hook.h"

namespace {
using Address = std::uint32_t;
constexpr Address consoleEnd = 0x8d000000u, release = 0x8c0165acu, allocate = 0x8c0164deu;
constexpr Address unusedChunks = 0x8c271a00u, releaseChunks = 0x8c161280u;
constexpr std::uint32_t unit = 32;  // a block starts with its next one and its size in units

void call(dream::sh4::Ctx& c, dream::Memory& m, Address function, std::uint32_t argument) {
    const auto pr = c.pr;
    c.r[4] = argument;
    dream::sh4::call_indirect(c, m, function);
    c.pr = pr;
}
}  // namespace

// syMallocInit, 8c0163fc, releases one block to the empty list. Do the same with
// the memory after the console's, less a page: copy loops may read past an end.
DC_HOOK_EXIT(heap_init) {
    m.write32(consoleEnd + 4, (utdc::ramEnd - consoleEnd - 4096) / unit);
    call(c, m, release, consoleEnd + unit);
}

// syMalloc, 8c0164de. On failure r5 still holds the units it looked for.
DC_HOOK_EXIT(heap_alloc) {
    if (c.r[0]) return;
    const auto bytes = (c.r[5] - 1) * unit;
    // An interrupt may have stopped the game halfway through the list.
    const auto* hooks = dream::sh4::hooks();
    const bool reclaim = m.read32(unusedChunks) && !(hooks && hooks->in_exception_frame());
    if (reclaim) {
        call(c, m, releaseChunks, 0);
        call(c, m, allocate, bytes);
    }
    // Where this hook is in place, the second call has already reported a failure.
    if (!reclaim || c.r[0]) utdc::log_memory(bytes, c.r[0] != 0);
}
