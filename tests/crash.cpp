// Crash a copy of this program in each way the game can die and read its log.
// It names the map and the rules, never a player, an address or a path.
#include "utdc.h"
#include "dream/runtime/system.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

static int nest(unsigned depth) {
    volatile char frame[4096];
    frame[depth % sizeof frame] = 1;
    return depth ? nest(depth - 1) + frame[0] : 0;
}

static void crash(const std::string& how, const char* path) {
    auto sys = std::make_unique<dream::System>();
    sys->ctx.pc = 0x8c1f093au;
    sys->ctx.pr = 0x8c1ef320u;
    sys->ctx.r[15] = 0x8cfff188u;
    const std::string url = how == "online" ? "private.net:7777/dm-Curse-dc" : "dm-Curse-dc?numbots=7?name=Private?dif=5";
    for (unsigned i = 0; i <= url.size(); ++i)
        sys->memory.write8(0x8c271a54u + i, static_cast<std::uint8_t>(url.c_str()[i]));
    // Like the game: the guest runs on a second thread.
    std::thread([&] {
        utdc::watch_crashes(path, sys->ctx, sys->memory);
        for (unsigned f = 0; f < 700; ++f) utdc::log_progress(f, f * 3'336'665ull, f / 2);
        if (how == "stack") std::exit(nest(1u << 20));
        if (how == "access") *static_cast<volatile int*>(nullptr) = 1;
        if (how == "throw") throw std::runtime_error("fatal");
        utdc::log_crash(how == "online" ? "cannot open /home/Private/file" : "handled");
    }).join();
}

int main(int argc, char** argv) {
    const std::string path = "crash-test.log";
    if (argc > 1) {
        crash(argv[1], path.c_str());
        return 0;
    }
    for (std::string how : {"stack", "access", "throw", "handled", "online"}) {
        std::remove(path.c_str());
        auto command = '"' + std::string(argv[0]) + "\" " + how;
#ifdef _WIN32
        command = '"' + command + '"';  // cmd takes the outer pair off
#endif
        const int rc = std::system(command.c_str());
        std::ifstream in(path);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        const auto has = [&](const char* s) { return text.find(s) != text.npos; };
        const bool online = how == "online";
        const std::string map = online ? "none\n" : "dm-Curse-dc?numbots=7?dif=5\n";
        if ((rc == 0) != (online || how == "handled") || text.rfind("Unreal Tournament DC Recomp ", 0) != 0 ||
            !has("crash: ") || !has("\nguest: pc 0x8c1f093a pr 0x8c1ef320 sp 0x8cfff188\nmap: ") ||
            !has(("map: " + map).c_str()) || has("rivate") ||
            !has(("\nrunning: frame 300, 150 renders, original, stack 0 KB, pc 0x8c1f093a pr 0x8c1ef320 sp 0x8cfff188, map " + map).c_str()) ||
            !has("\nrunning: frame 600, ") || has("frame 601") ||
            has("KB down the game's stack") != (how == "stack")) {
            std::fprintf(stderr, "%s, exit %d, log:\n%s", how.c_str(), rc, text.c_str());
            return EXIT_FAILURE;
        }
    }
    std::remove(path.c_str());
    return 0;
}
