// The session log. A line every few seconds shows where the game was if it
// freezes, and a fatal fault leaves its reason. Everything the handler needs is
// prepared here: it may have no heap to use and hardly any stack.
#include "utdc.h"
#include "dream/runtime/memory.h"
#include "dream/runtime/sh4/ctx.h"

#include <csignal>
#include <cstdlib>
#include <cstring>
#include <iterator>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace utdc {
namespace {
std::FILE* log = nullptr;
const dream::sh4::Ctx* guest = nullptr;
dream::Memory* memory = nullptr;
std::uintptr_t stackTop = 0;
char url[256], buffer[2048];

// The map and the rules from the travel URL. The other options hold the
// player's name, and the URL of a network game is an address.
void print_map() {
    constexpr std::uint32_t travel = 0x8c271a54u;
    for (std::uint32_t i = 0; i + 1 < sizeof url; ++i)
        if (!(url[i] = static_cast<char>(memory->read8(travel + i)))) break;
    const char* part = std::strtok(url, "?");
    const auto size = part ? std::strlen(part) : 0;
    if (size < 4 || std::strcmp(part + size - 3, "-dc") || std::strpbrk(part, "/\\:.@ ")) {
        std::fputs("none\n", log);
        return;
    }
    std::fputs(part, log);
    while ((part = std::strtok(nullptr, "?")))
        for (const char* key : {"game=", "match=", "numbots=", "dif="})
            if (!std::strncmp(part, key, std::strlen(key))) std::fprintf(log, "?%s", part);
    std::fputc('\n', log);
}

void on_fault(const char* kind, unsigned long code, std::uintptr_t address) {
    static volatile std::sig_atomic_t once = 0;
    if (once) return;
    once = 1;
    char reason[96];
    int n = std::snprintf(reason, sizeof reason, "%s 0x%lx", kind, code);
    // An overflow touches the page below the deepest frame. Farther than any
    // stack reaches, the address is just a wild pointer.
    if (address && address < stackTop && stackTop - address < (1u << 26))
        std::snprintf(reason + n, sizeof reason - n, ", %llu KB down the game's stack",
                      static_cast<unsigned long long>((stackTop - address) >> 10));
    log_crash(reason);
}

#ifdef _WIN32
LPTOP_LEVEL_EXCEPTION_FILTER next = nullptr;
LONG WINAPI on_exception(EXCEPTION_POINTERS* e) {
    // Windows names an overflow itself, but not every version adds the address.
    const auto code = e->ExceptionRecord->ExceptionCode;
    on_fault("exception", code,
             code == EXCEPTION_STACK_OVERFLOW ? static_cast<std::uintptr_t>(e->ContextRecord->Rsp) : 0);
    return next ? next(e) : EXCEPTION_EXECUTE_HANDLER;
}
void on_abort(int code) { on_fault("signal", static_cast<unsigned long>(code), 0); }
#else
void on_signal(int code, siginfo_t* info, void*) {
    on_fault("signal", static_cast<unsigned long>(code),
             code == SIGABRT ? 0 : reinterpret_cast<std::uintptr_t>(info->si_addr));
    std::raise(code);  // SA_RESETHAND: this one ends the process as usual
}
#endif
}  // namespace

void watch_crashes(const char* path, const dream::sh4::Ctx& c, dream::Memory& m) {
    if (!*path) return;
    // Append: the report of a normal end comes after this handle's first line.
    std::remove(path);
    if (!(log = std::fopen(path, "a"))) return;
    std::setvbuf(log, buffer, _IOFBF, sizeof buffer);
    std::fprintf(log, "Unreal Tournament DC Recomp %s\n", UTDC_VERSION);
    std::fflush(log);
    guest = &c;
    memory = &m;
    stackTop = reinterpret_cast<std::uintptr_t>(&path);
#ifdef _WIN32
    ULONG spare = 64 * 1024;
    SetThreadStackGuarantee(&spare);
    next = SetUnhandledExceptionFilter(on_exception);
    std::signal(SIGABRT, on_abort);
#else
    static char spare[64 * 1024];
    stack_t stack{};
    stack.ss_sp = spare;
    stack.ss_size = sizeof spare;
    sigaltstack(&stack, nullptr);
    struct sigaction action {};
    action.sa_sigaction = on_signal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | static_cast<int>(SA_RESETHAND);
    for (int code : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(code, &action, nullptr);
#endif
}

void log_progress(std::uint64_t frame, std::uint64_t cycles, std::uint64_t renders) {
    static std::uint64_t last = 0;
    const auto now = cycles / (5 * 200'000'000ull);  // seconds of the 200 MHz device clock
    if (!log || now == last) return;
    last = now;
    // Loops that nest on the host stack are what used to crash the port. This
    // runs inside the guest's calls, so it shows them long before they end it.
    const auto here = reinterpret_cast<std::uintptr_t>(&now);
    const auto depth = here < stackTop ? stackTop - here : 0;
    std::fprintf(log, "running: frame %llu, %llu renders, %s, stack %llu KB, pc 0x%08x pr 0x%08x sp 0x%08x, map ",
                 static_cast<unsigned long long>(frame), static_cast<unsigned long long>(renders),
                 unlocked ? "unlocked" : fast ? "60 fps" : "original", static_cast<unsigned long long>(depth >> 10),
                 guest->pc, guest->pr, guest->r[15]);
    print_map();
    std::fflush(log);
}

void log_memory(std::uint32_t bytes, bool recovered) {
    static unsigned lines = 0;
    if (!log || ++lines > 32) return;
    std::fprintf(log, "memory: %s for %u bytes\n", recovered ? "reclaimed scratch blocks" : "no room", bytes);
    std::fflush(log);
}

void log_crash(const char* reason) {
    if (!log) return;
    // A path can hold the name of an account.
    if (std::strpbrk(reason, "/\\")) reason = "runtime error";
    std::fprintf(log, "crash: %s\nguest: pc 0x%08x pr 0x%08x sp 0x%08x\nmap: ", reason, guest->pc, guest->pr,
                 guest->r[15]);
    std::fflush(log);
    print_map();
    std::fflush(log);
}
}  // namespace utdc
