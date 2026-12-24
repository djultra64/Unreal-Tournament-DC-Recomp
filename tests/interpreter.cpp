// Loops that pass through code without a translation must not nest on the host
// stack: that is what used to end matches on Curse, first on Windows. The guest
// code is assembled by hand and three functions stand in for translated ones.
#include "dream/runtime/hle/bios.h"
#include "dream/runtime/system.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <memory>

namespace {
using dream::Memory;
using dream::sh4::Ctx;

constexpr std::uint32_t loop = 0x8c030000u, afterCall = 0x8c030008u, body = 0x8c030100u,
                        tail = 0x8c020000u, epilogue = 0x8c020100u, biosJump = 0x8c020200u, done = 0x8c040000u;
unsigned depth = 0, deepest = 0, passes = 0;
bool returned = false;

struct Nesting {
    Nesting() { if (++depth > deepest) deepest = depth; }
    ~Nesting() { --depth; }
};

void check(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "%s: %u passes, %u deep\n", what, passes, deepest);
    std::exit(EXIT_FAILURE);
}

// r4 selects how a pass goes through the fallback: a jump out of the function
// and back to its start, or a call whose last part has no translation.
void resume_loop(Ctx& c, Memory& m, std::uint32_t) {
    Nesting here;
    while (++passes < 1000) {
        if (c.r[4]) {
            dream::sh4::call_indirect(c, m, tail);
            return;
        }
        c.pr = afterCall;
        dream::sh4::call_indirect(c, m, body);
    }
    c.pr = done;
}
void run_loop(Ctx& c, Memory& m) { resume_loop(c, m, loop); }

// Saves PR like a prologue. The live PR is then that of a call it made.
void run_body(Ctx& c, Memory& m) {
    c.r[15] -= 4;
    m.write32(c.r[15], c.pr);
    c.pr = body + 0x20;
    dream::sh4::call_indirect(c, m, epilogue);
}

void run_syscall(Ctx& c, Memory&) { c.r[0] = 7; }

const dream::sh4::FunctionEntry functions[] = {
    {loop, run_loop, nullptr, 0, loop + 0x40, resume_loop},
    {body, run_body, nullptr, 0, body + 0x40, nullptr},
    {dream::hle::Bios::kHookSystem, run_syscall}};

void put(Memory& m, std::uint32_t at, std::initializer_list<unsigned> words) {
    for (unsigned w : words) {
        m.write16(at, static_cast<std::uint16_t>(w));
        at += 2;
    }
}
}  // namespace

int main() {
    dream::sh4::register_functions(functions, 3);
    auto sys = std::make_unique<dream::System>();
    sys->install();
    auto& m = sys->memory;
    auto& c = sys->ctx;
    // mov.l target,r2 ; jmp @r2 ; nop ; nop ; target
    put(m, tail, {0xd201, 0x422b, 0x0009, 0x0009, loop & 0xffff, loop >> 16});
    constexpr auto hook = dream::hle::Bios::kHookSystem;
    put(m, biosJump, {0xd201, 0x422b, 0x0009, 0x0009, hook & 0xffff, hook >> 16});
    // lds.l @r15+,pr ; rts ; nop
    put(m, epilogue, {0x4f26, 0x000b, 0x0009});
    for (unsigned jump : {1u, 0u}) {
        depth = deepest = passes = 0;
        c.r[4] = jump;
        c.r[15] = 0x8c00f400u;
        c.pr = done;
        dream::sh4::run_guest(c, m, loop);
        check(passes == 1000 && !depth && deepest < 3, jump ? "jump out of a loop" : "return into a loop");
        check(c.r[15] == 0x8c00f400u, "guest stack");
    }
    // A BIOS call is not code to resume at. It returns to the caller as usual.
    c.pr = done;
    try {
        dream::sh4::call_indirect(c, m, biosJump);
        returned = c.r[0] == 7 && c.pr == done;
    } catch (const dream::sh4::NonLocalReturn&) {
    }
    check(returned, "BIOS call");
    return 0;
}
