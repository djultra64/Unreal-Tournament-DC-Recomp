#include "settings.h"
#include "utdc.h"

#include <SDL3/SDL.h>
#include <toml.hpp>

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace utdc {
namespace fs = std::filesystem;

namespace {
fs::path root;

std::string env(const char* key) {
    const char* s = std::getenv(key);
    return s ? s : "";
}

fs::path data_root() {
    if (auto data = env("RECOMPLAUNCHER_DATA"); !data.empty())
        return fs::absolute(data);
    char* pref = SDL_GetPrefPath(nullptr, "UnrealDC");
    if (!pref)
        throw std::runtime_error(SDL_GetError());
    fs::path path(pref);
    SDL_free(pref);
    return path;
}

int height_for(std::string_view value) {
    if (value == "720" || value == "720p") return 720;
    if (value == "1080" || value == "1080p") return 1080;
    if (value == "1440" || value == "1440p") return 1440;
    if (value == "2160" || value == "2160p" || value == "4k") return 2160;
    throw std::runtime_error("Invalid resolution. Use 720, 1080, 1440 or 2160.");
}

std::string rate_for(std::string_view value) {
    if (value == "original" || value == "60" || value == "unlocked")
        return std::string(value);
    throw std::runtime_error("Invalid frame rate. Use original, 60 or unlocked.");
}

void read_settings(const fs::path& path, Settings& s, toml::table& file) {
    if (!fs::exists(path))
        return;
    auto parsed = toml::parse_file(path.string());
    if (!parsed) {
        std::cerr << parsed.error() << '\n';
        throw std::runtime_error("Could not read " + path.string());
    }
    file = std::move(parsed).table();
    s.height = height_for(std::to_string(file["height"].value_or(s.height)));
    s.fps = rate_for(file["fps"].value_or(s.fps));
    s.wide = file["wide"].value_or(s.wide);
    s.dual = file["dual_stick"].value_or(s.dual);
    s.invert = file["invert_y"].value_or(s.invert);
    s.bots = file["bots"].value_or(s.bots);
    if (s.bots < -1 || s.bots > 7)
        throw std::runtime_error("The bots setting must be between -1 and 7.");
    s.unlock = file["unlock"].value_or(s.unlock);
    s.quick = file["quick"].value_or(s.quick);
    s.vsync = file["vsync"].value_or(s.vsync);
    s.fullscreen = file["fullscreen"].value_or(s.fullscreen);
}

void write_settings(const fs::path& path, const Settings& s, toml::table& file) {
    file.insert_or_assign("height", s.height);
    file.insert_or_assign("fps", s.fps);
    file.insert_or_assign("wide", s.wide);
    file.insert_or_assign("dual_stick", s.dual);
    file.insert_or_assign("invert_y", s.invert);
    file.insert_or_assign("bots", s.bots);
    file.insert_or_assign("unlock", s.unlock);
    file.insert_or_assign("quick", s.quick);
    file.insert_or_assign("vsync", s.vsync);
    file.insert_or_assign("fullscreen", s.fullscreen);
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out << "# Choose a render height of 720, 1080, 1440 or 2160. Set wide to true for 16:9.\n"
           "# Set fps to \"original\", \"60\" or \"unlocked\". Set fullscreen to false for a window.\n"
           "# dual_stick separates movement and aim. invert_y reverses vertical stick look.\n"
           "# vsync synchronizes presentation to the display in all three frame rate modes.\n"
           "# Set bots to -1 for the game default or 0 through 7 for Practice.\n"
           "# unlock opens maps and tournaments without awarding victories.\n"
           "# quick starts a Practice match in Babylon.\n"
        << toml::toml_formatter{file, toml::format_flags::none} << '\n';
    out.close();
    if (!out)
        throw std::runtime_error("Could not save " + path.string());
    fs::rename(tmp, path);
}

std::string choose_disc() {
    struct Result {
        std::string path;
        std::atomic<bool> done{false};
    } result;
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    static constexpr SDL_DialogFileFilter types[]{{"Unreal Tournament NTSC-U", "chd;gdi"}};
    SDL_ShowOpenFileDialog([](void* data, const char* const* files, int) {
        auto& r = *static_cast<Result*>(data);
        if (files && files[0])
            r.path = files[0];
        if (!files)
            std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        r.done = true;
    }, &result, nullptr, types, 1, nullptr, false);
    SDL_Event event;
    while (!result.done)
        SDL_WaitEventTimeout(&event, 30);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return result.path;
}

void rotate_log() {
    std::error_code ec;
    for (int i = 3; i >= 1; --i) {
        const auto src = i == 1 ? "latest.log" : "previous-" + std::to_string(i - 1) + ".log";
        const auto dst = "previous-" + std::to_string(i) + ".log";
        fs::rename(root / "logs" / src, root / "logs" / dst, ec);
    }
}
}  // namespace

std::string data_file(const std::string& relative) {
    return (root / relative).string();
}

void save_settings(const Settings& settings) {
    try {
        const auto path = root / "utdc.toml";
        toml::table file;
        Settings previous;
        read_settings(path, previous, file);
        write_settings(path, settings, file);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "UTDC: settings apply to this session only. %s\n", e.what());
    }
}

int configure(std::vector<std::string>& args) {
    const auto has = [&](std::string_view name) {
        return std::find(args.begin() + 1, args.end(), name) != args.end();
    };
    if (has("--help") || has("-h"))
        return -1;
    const bool dev = has("--config");
    const bool launcher = env("RECOMPLAUNCHER") == "1";
    const bool verify = has("--verify");
    Settings s;
    toml::table file;
    s.fullscreen = !dev;
    if (dev) {
        // Preserve the low-level dreamcomp CLI used for diagnostics and captures.
        s.wide = false;
        s.height = 0;
        s.fps = "original";
    }
    if (!verify) {
        root = data_root();
        for (auto dir : {"user", "logs", "cache", "captures"})
            fs::create_directories(root / dir);
        if (!dev)
            read_settings(root / "utdc.toml", s, file);
    }
    // Big Picture starts directly in the game. Respect a player who has
    // explicitly selected windowed mode, including on a desktop TV setup.
    if (!dev && env("RECOMPLAUNCHER_MODE") == "bigpicture" && !file.contains("fullscreen"))
        s.fullscreen = true;

    std::string disc, present;
    std::vector<std::string> pass;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto& arg = args[i];
        auto value = [&]() -> std::string {
            if (++i == args.size() || args[i].empty())
                throw std::runtime_error("Missing value for " + arg);
            return args[i];
        };
        if (arg == "--game" || arg == "--disc") disc = value();
        else if (arg.starts_with("--game=")) disc = arg.substr(7);
        else if (arg == "--resolution") s.height = height_for(value());
        else if (arg == "--frame-rate") s.fps = rate_for(value());
        else if (arg == "--uhd") { s.height = 2160; s.wide = true; }
        else if (arg == "--wide" || arg == "--4-3") s.wide = arg == "--wide";
        else if (arg == "--original-fps") s.fps = "original";
        else if (arg == "--60fps") s.fps = "60";
        else if (arg == "--unlocked") s.fps = "unlocked";
        else if (arg == "--dual-stick" || arg == "--classic-pad") s.dual = arg == "--dual-stick";
        else if (arg == "--invert-y" || arg == "--normal-y") s.invert = arg == "--invert-y";
        else if (arg == "--fullscreen" || arg == "--windowed") s.fullscreen = arg == "--fullscreen";
        else if (arg == "--vsync" || arg == "--no-vsync") {
            s.vsync = arg == "--vsync";
            present.clear();
        } else if (arg == "--present-mode") {
            // Keep the engine's diagnostic modes and its argument validation.
            present = value();
            s.vsync = present != "immediate";
        }
        else if (arg == "--quick" || arg == "--menu") s.quick = arg == "--quick";
        else if (arg == "--bots") {
            const auto count = value();
            if (count == "default") s.bots = -1;
            else if (count.size() == 1 && count[0] >= '0' && count[0] <= '7')
                s.bots = count[0] - '0';
            else throw std::runtime_error("Use --bots default or a number from 0 to 7.");
        }
        else if (arg == "--unlock-all" || arg == "--normal-progress") s.unlock = arg == "--unlock-all";
        else if (arg != "--settings" && arg != "--verify") pass.push_back(arg);
    }
    if (disc.empty() && !dev && !launcher && !verify) {
        disc = choose_disc();
        if (disc.empty())
            return 0;
    }
    if (disc.empty() && !dev)
        throw std::runtime_error("Specify your NTSC-U CHD or GDI with --game.");
    // CLI overrides are transient until the in-game panel is confirmed.
    if (!dev && !verify && !fs::exists(root / "utdc.toml"))
        write_settings(root / "utdc.toml", Settings{}, file);
    currentSettings = s;
    std::vector<std::string> run{args[0]};
    if (!disc.empty())
        run.insert(run.end(), {"--disc", disc});
    if (!dev && !verify) {
        run.push_back("--window");
        if (!has("--vmu"))
            run.insert(run.end(), {"--vmu", data_file("user/player1.vmu")});
        if (!has("--report")) {
            rotate_log();
            run.insert(run.end(), {"--report", data_file("logs/latest.log")});
        }
    }
    if (s.quick && !has("--press")) {
        // The packaged game always has a VMU. Allow the title to fade in,
        // then give each menu transition 65 NTSC ticks. The no-VMU developer
        // path needs an extra Start to dismiss the warning.
        const char* presses = !dev || has("--vmu")
            ? "start@270,a@335,a@400,a@465,a@530,a@595,a@660,up@725,a@790"
            : "start@300,start@550,a@650,a@730,a@810,a@890,a@970,a@1050,up@1130,a@1210";
        run.insert(run.end(), {"--rtc-seed", "1", "--press", presses});
    }
    run.push_back(s.dual ? "--dual-stick" : "--classic-pad");
    if (s.invert) run.push_back("--invert-y");
    if (s.fullscreen) run.push_back("--fullscreen");
    run.push_back(s.wide ? "--wide" : "--4-3");
    renderHeight = static_cast<unsigned>(s.height);
    fast = s.fps != "original";
    unlocked = s.fps == "unlocked";
    if (present.empty()) present = s.vsync ? "vsync" : "immediate";
    run.insert(run.end(), {"--present-mode", present});
    if (s.vsync && s.fps == "60" && !has("--sync-display"))
        run.push_back("--sync-display");
    if (unlocked && (has("--unthrottled") || has("--interpolate") || has("--interpolate-auto")))
        throw std::runtime_error("Unlocked mode requires real-time pacing and no interpolation.");
    verifyOnly = verify;
    if (!dev)
        std::printf("UTDC: %dp %s fps=%s %s %s %s bots=%d unlock=%d vsync=%d\n", s.height, s.wide ? "16:9" : "4:3",
                    s.fps.c_str(), s.dual ? "dual" : "classic", s.invert ? "invert-y" : "normal-y",
                    s.fullscreen ? "fullscreen" : "windowed", s.bots, s.unlock, s.vsync);
    run.insert(run.end(), pass.begin(), pass.end());
    args = std::move(run);
    return -1;
}
}  // namespace utdc
