# Unreal Tournament DC Recomp

![Unreal Tournament DC Recomp gameplay](https://raw.githubusercontent.com/djultra64/Unreal-Tournament-DC-Recomp/05e584169e2efe65de52282f5a6ee23ee4ed045f/docs/screenshot.png)

**v0.6.3** · Windows and Linux · x86-64 · By [DJ Ultra64](https://github.com/djultra64)

Play the Dreamcast edition of Unreal Tournament on PC with a wider field of view, modern controls and local split-screen. The port uses [dreamcomp](https://github.com/danielgomesvieira2000/dreamcomp) to recompile the Dreamcast executable and Vulkan to draw each frame. Change settings from the game's own **Options** menu.

This project was created with AI assistance. If that's not your cup of tea, feel free to move along.

<a href="https://recomplauncher.com/"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

[Download](https://github.com/djultra64/Unreal-Tournament-DC-Recomp/releases/tag/v0.6.3) · [First match](#first-match) · [Controls](#controls) · [Settings](#settings) · [Saves](#saves-and-settings) · [Known limits](#coverage-and-known-limits) · [Build](#build-from-source)

> **Bring your own disc.** You need a dump of the US Dreamcast release **T15125N, NTSC-U, V1.000**. Use a CHD or a GDI with all of its track files. Keep it accessible while playing. The port verifies the executable on the disc and streams the maps, textures and music from it.

## Installation

Use a 64-bit PC with a Vulkan 1.1 graphics driver. Pick **one** package for your system. Each is portable. Keep the executable, libraries and manifest together.

| System | File in the release | How to start |
| --- | --- | --- |
| Windows 10 or later | `Windows-x64.zip` | Extract the ZIP and open `UnrealDC.exe`. |
| Linux with glibc 2.38 or later | `Linux-x64.tar.gz` | Extract the archive and run `./AppRun` from its directory. |
| Linux with glibc 2.38 or later | `Linux-x64.AppImage` | Grant execute permission and run the AppImage. If mounting fails, use the tar archive. |

The table shows filename endings. Choose the file starting with `Unreal-Tournament-DC-Recomp-v0.6.3-`. The GitHub source archives are for building the port.

**Standalone.** Open the game, select your disc image and leave the drive mounted. You can also pass the path with `--game`. To update, close the game, back up your data and extract the new build into a fresh folder.

**RecompLauncher.** Install [Unreal Tournament DC Recomp](https://recomplauncher.com/game/unreal-tournament-dc-recomp) from the catalog and choose your disc image in **Easy Setup**. After setup, **Play** opens the game directly in both Desktop and Big Picture modes.

If you already extracted the Windows ZIP or Linux tar archive, use **Settings → Bring Your Games → Pick a Folder** to import the folder containing `recomplauncher.json` and the executable.

During setup, the [manifest](recomplauncher.json) runs the game in verification mode to check `UTDC.BIN` against NTSC-U V1.000 (T15125N). Keep the disc image available for Play, along with all tracks if you use GDI. The launcher recognizes one verified CHD by size and CRC32. A recompressed CHD or a GDI may lack a verification badge even when it passes the setup check.

## First match

1. Open **Practice**, select a game type and pick a map. For a quick test, try Deathmatch on Babylon.
2. In **Game Setup**, highlight **Bots**, confirm, adjust the count, then confirm again. Choose **Play** using the device you want for this match.
3. At **Press Fire to start**, press the right trigger or left mouse button. Press Start or Esc to pause. **Exit Game** returns to the main menu. **Quit Game → Yes** closes the program.

For **two-player split-screen**, connect two controllers before starting local Practice. Both views expand around their own centers. Local players and bots share eight slots, so one player can face seven bots and two players can face six.

## Controls

Use the D-pad, left stick, arrow keys or WASD to navigate. A or Enter accepts, B or Esc goes back. The mouse wheel navigates and left or right click accepts or goes back. You can point directly at the new settings rows.

**The device that starts the match stays active through gameplay and pause.** Return to the main menu to switch. Moving the mouse alone leaves the current device selected. Quick start defaults to a connected gamepad when there has been no input.

| Action | Dual-stick controller | Keyboard and mouse |
| --- | --- | --- |
| Move | Left stick | WASD |
| Look | Right stick | Mouse |
| Primary / alternate fire | RT / LT | Left / right click |
| Previous / next weapon | LB / RB (L1 / R1) | Wheel up / down |
| Select a weapon | - | 1 to 9 and 0 |
| Jump | A | Space |
| Crouch | B | C |
| Target lock | X | E |
| Scoreboard | Y | Tab |
| Pause | Start | Esc |
| Center view | R3 | End |

- **Options → Controller → Player 1 → Button Bindings** lets you remap buttons and triggers. Assigning an occupied button swaps actions. Scroll down for movement stick, sensitivity, dead zone, vertical inversion and the classic Dreamcast layout. PC button assignments are shared between controllers.
- **Options → Keyboard & Mouse** lets you rebind keys, buttons and the wheel, change mouse sensitivity and invert vertical look. Use **Reset Defaults** to restore the selected device. Change layouts or configure the other device at the main menu.
- **Number keys** select the same weapon groups as the Dreamcast keyboard: 1 Impact Hammer or Translocator, 2 Enforcer, 3 Bio Rifle, 4 Shock Rifle, 5 Pulse Gun, 6 Ripper, 7 Minigun, 8 Flak Cannon, 9 Rocket Launcher and 0 Sniper Rifle or Redeemer. Press the key again to change between two weapons in one group. Weapons you do not carry are ignored. Each group has its own row in **Options → Keyboard & Mouse**. Page Up and Page Down, or LB and RB, scroll the list by page. A row that shows **-** has no key.
- **Slope Look** tilts the view on stairs and ramps and levels it on flat ground while you walk. The Dreamcast game turns this off when a mouse is connected, so it is **Off** for the mouse by default. Change it in **Options → Keyboard & Mouse**. Controllers keep the original switch, **On** by default and separate for each player, in **Options → Controller → Player 1 → Slope Look**. Confirm and enter Practice to let the game write that one to the VMU.
- **Center View** levels the view with one press. The key is End, as on the Dreamcast, and the button is R3. You can rebind both. The classic Dreamcast layout has no button for it.
- **Options → Controller → Player 1 → Auto Aim** applies to that player. With **Off**, aim follows the camera before weapon spread. **On** retains the original assistance. Confirm and enter Practice to let the game write the setting to the VMU. Mouse aim is manual. Target lock remains a separate action.
- **Alt+Enter** toggles fullscreen. **F10** shows the frame rate. **F12** captures a frame. Hold **Back + Start** for 1.2 seconds to quit.

### Controller vibration

Each weapon has its own recoil. Hits scale with damage, nearby blasts fade with distance and death triggers a strong pulse followed by a low rumble. In split-screen, each controller follows its own player.

1. In **Options → Miscellaneous → Player 1 → Vibration**, choose **On** for gameplay. Each player has a separate switch. Confirm and enter Practice to save it to the VMU.
2. Open **Options → Controller → Player 1 → Button Bindings** and scroll down to **Vibration Strength**. Left and right change the shared intensity in 10% steps. The default is 100%. At 0% all controllers are silent.
3. Select **Test Vibration** and press A on the controller you want to try. Enter or a mouse click tests the first connected controller. The test uses the draft strength even if the player's in-game switch is off.
4. Press Start or choose **Accept** to save. B or **Cancel** discards the change.

The launch option `--rumble N` scales both gameplay and the test pulse by N percent. Use `--rumble 0` to silence both without changing the saved settings.

## Settings

Open **Options → Video & Game** from the main menu or pause. Use left and right to change a value. **Accept** or Start saves changes on the new pages. **Cancel** discards them. RecompLauncher exposes the same ten settings in its game entry.

| Setting | Default | Choices |
| --- | --- | --- |
| Internal resolution | 1080p | 720p, 1080p, 1440p, 2160p |
| Aspect ratio | 16:9 | Expanded 16:9 or original 4:3 |
| Frame rate | 60 FPS | Original, 60 FPS, Unlocked |
| Display | Fullscreen | Fullscreen or windowed |
| VSync | On | On or Off |
| Controller | Dual stick | Dual stick or classic Dreamcast |
| Vertical axis | Normal | Normal or inverted |
| Practice bots | Game default | Game default or 0–7 |
| Unlock all | Off | Off or On |
| Startup | Main menu | Main menu or Babylon with bots |

**Widescreen and 4K.** The port increases the horizontal field of view before Unreal discards off-screen geometry. At 2160p, the view expands from 2880 to 3840 pixels across while preserving vertical framing and proportions. The HUD moves to the edges and the crosshair stays centered. Static loading art uses darkened side margins. Original textures and movies retain their source detail. Menus use the disc's lettering with softer edges, so no font installation is needed.

**Timing and tearing.** Original keeps the Dreamcast's variable cadence. The 60 FPS preset targets a new frame each NTSC interval, about 59.94 Hz. Unlocked measures how often frames reach the display system and adapts the game clock to external frame limits. For example, you can keep a 75 FPS limit on a 120 Hz display without slowing down the match. Menus retain their normal timing. Below 59.9 FPS the port can skip presentations to keep simulation and audio moving. VSync Off requests immediate presentation, which can cause tearing. Desktop compositors may still enforce synchronization. Performance varies by scene and hardware.

**Practice and progression.** Practice Bots sets the initial count the next time you open Game Setup. Choose zero to explore alone. Unlock All exposes 37 additional Practice maps on a fresh card and opens all four tournament ladders. Reopen the map list after applying it. Turn it off to use your own progress again. The toggle awards no wins. Playing a tournament or creating a profile can still write to the VMU.

**Music and loading.** The menu plays track 17 of the disc and Babylon uses track 8. Set **Options → Audio → Music Volume** and keep every track with your GDI. All three frame-rate modes accelerate map preparation and restore gameplay timing before the first 3D view.

## Saves and settings

RecompLauncher supplies `RECOMPLAUNCHER_DATA`. Standalone installations use `%APPDATA%\UnrealDC` on Windows and `$XDG_DATA_HOME/UnrealDC` on Linux, normally `~/.local/share/UnrealDC`. Close the game before copying files. Move the entire `user` folder to transfer progress and bindings. Back up `utdc.toml` separately to keep your video and startup preferences.

| Path under the data directory | Contents |
| --- | --- |
| `utdc.toml` | Shared port and launcher settings |
| `user/player1.vmu` | Dreamcast memory card |
| `user/controls-v2.txt` | PC bindings, stick selection, sensitivity, dead zone, vibration strength and Slope Look for the mouse. Files from v0.5 load unchanged. A new row stays unassigned if you already use its default key. If you leave an older action unassigned, v0.5 uses a free default for it. Saving in v0.5 drops the new rows |
| `user/bindings.txt` | Legacy control profile, if present |
| `logs/` | Latest report and three earlier runs, with a progress line every five seconds |
| `captures/` | PPM screenshots and diagnostic captures |
| `cache/` | Local Vulkan cache |

## Command line and troubleshooting

Run these examples in the extracted Linux directory. On Windows, use `.\UnrealDC.exe` in PowerShell and a Windows path to your image. Command-line overrides last for the current run unless you save settings in the game.

```bash
./AppRun --game "/games/UT.chd" --verify
./AppRun --game "/games/UT.chd" --menu --unlock-all --bots 7
./AppRun --game "/games/UT.chd" --quick --resolution 2160 --wide --frame-rate unlocked --vsync
./AppRun --game "/games/UT.gdi" --menu --resolution 1080 --4-3 --frame-rate original --classic-pad
./AppRun --game "/games/UT.chd" --normal-progress --bots default --windowed --dual-stick --60fps
```

- **Disc check fails.** Run `--verify` first. A matching disc prints `T15125N OK` without opening a window. Exit code 3 indicates a revision mismatch. For code 2 check the path, permissions, settings and Vulkan driver.
- **Quick start stops in a menu.** It automates the original Practice menu. An existing profile may change the sequence. Launch with `--menu` and choose Practice manually.
- **Settings prevent startup.** Close the game and rename `utdc.toml` to keep a backup. Leave the VMU in place. Try `--windowed --resolution 720 --frame-rate 60 --vsync`.
- **A match freezes or crashes.** Save `logs/latest.log` before you start the game again. The next start moves it to `logs/previous-1.log`. Copy its first line, the last three `running:` lines and, after a crash, the `crash:`, `guest:` and `map:` lines into your report. Add any `memory:` lines. They hold the version, the map, the position in the game code and the frame rate setting. Player names, network addresses and paths are left out. Say whether you played Tournament or Practice, for how long and with how many bots. Keep any `.dmp` files private.
- **A map flickers or input stops.** Include the build, OS, GPU, driver, map, mode, local players, bot count, controls, video settings and steps to reproduce. Review `logs/latest.log` for private paths before sharing it. Keep disc files, memory dumps and saves private.

## Coverage and known limits

- The port gives the game the 64 MB that the SH-4 sets aside for main memory. The console had 16 MB, and the original could run out in a long match with many explosions. It then overwrote its own data and crashed.
- This build targets the US Dreamcast disc. Other regions, the original PC game's files and online services are outside the tested scope of this release.
- Two-player local play requires two controllers. Keyboard plus a single controller cannot fill both ports. Three- and four-player layouts still need validation.
- Tests cover virtual SDL devices, long pauses, returning from Deathmatch, menu transitions and separate 4:3 and 16:9 views. Slope Look was tested on Babylon and Deck16, Center View on Babylon. The graphics work included passes through all 14 Capture the Flag maps, with extra checks near the bases on Face and Face2. Routes, effects and driver combinations remain open to further testing.
- Native Windows graphics, high-refresh displays and physical controller combinations need broader testing before 1.0. Tested routes run without dreamcomp's fallback interpreter, which still covers any SH-4 code that translation misses.

## Build from source

Build from the repository root. You need Git, CMake 3.24 or newer, Ninja, a C++20 compiler, Python 3.11 or newer, SDL3 development files, Vulkan headers and loader, and `glslc`. For CHD extraction, install `chdman` or point `DCDISC_LIBCHDR` to a shared libchdr library. GDI input needs no CHD extractor.

### 1. Pin dreamcomp and prepare the input

Run these Git commands in either shell. CMake also accepts an external checkout via `-DDREAMCOMP_DIR=...`. If you use one, adjust the Python module path below and pass `--dreamcomp` to the packager.

```sh
git clone https://github.com/danielgomesvieira2000/dreamcomp.git .local/dreamcomp
git -C .local/dreamcomp checkout --detach 2f7b7c333e1600ba70c506b86ae1789edf8d5447
git -C .local/dreamcomp submodule update --init --recursive
```

The preparation tool extracts only `UTDC.BIN` to `.local/disc-files/`. Both it and CMake check SHA-256 against the US revision. CMake patches private copies of the translator and runtime sources and divides the translation into 48 units plus relocation units. Keep the generated directory private. The executable still checks the disc at runtime.

### 2. Compile and run unit tests

**Linux with Bash**

```bash
disc="/games/UT.chd"
export PYTHONPATH="$PWD/.local/dreamcomp/engine/tools/dcdisc"
python3 tools/prepare_game.py "$disc"
build=.local/build-linux
cmake -G Ninja -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build "$build" --target utdc_boot utdc_controls_test utdc_viewport_test \
  utdc_timing_test utdc_selector_test utdc_rumble_test utdc_cdda_test utdc_practice_test \
  utdc_typography_test utdc_bindings_test utdc_memory_test utdc_interpreter_test utdc_crash_test -j 8
ctest --test-dir "$build" --output-on-failure
"$build/utdc_boot" --game "$disc" --verify
```

On Bazzite, after preparing the input, you can use `bash tools/build-linux.sh` instead of the CMake commands. It uses rsync and the Freedesktop 25.08 Flatpak SDK, with `UTDC_BUILD_DIR` defaulting to `~/.cache/utdc-build` and `UTDC_JOBS` to 8. Use `build="${UTDC_BUILD_DIR:-$HOME/.cache/utdc-build}/build"` for the output path.

**Windows with MSYS2 UCRT64 and PowerShell**

```powershell
$ucrt = 'C:\msys64\ucrt64\bin'
$env:Path = "$ucrt;$env:SystemRoot\System32;C:\msys64\usr\bin;" + $env:Path
$env:PYTHONPATH = "$PWD\.local\dreamcomp\engine\tools\dcdisc"
$disc = 'D:\Games\UT.chd'
$build = '.local\build-windows'
python tools/prepare_game.py $disc
cmake -G Ninja -S . -B $build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DPython3_EXECUTABLE=$ucrt\python.exe"
cmake --build $build --target utdc_boot utdc_controls_test utdc_viewport_test utdc_timing_test utdc_selector_test utdc_rumble_test utdc_cdda_test utdc_practice_test utdc_typography_test utdc_bindings_test utdc_memory_test utdc_interpreter_test utdc_crash_test -j 8
ctest --test-dir $build --output-on-failure
& "$build\utdc_boot.exe" --game $disc --verify
```

### 3. Make portable packages

On **Windows**, use the UCRT64 binary and libraries from the same toolchain.

```powershell
python tools/package.py --platform Windows --binary "$build\utdc_boot.exe" --libs $ucrt --strip "$ucrt\strip.exe"
```

On **Linux**, supply `mksquashfs`, an x86-64 Type 2 AppImage runtime and its license named `LICENSE-type2-runtime` next to the runtime file. Set `APPIMAGE_RUNTIME` to the full path to that file. Adjust `sdk` to the library directory used by your build.

```bash
sdk="$HOME/.local/share/flatpak/runtime/org.freedesktop.Sdk/x86_64/25.08/active/files/lib/x86_64-linux-gnu"
python3 tools/package.py --platform Linux --binary "$build/utdc_boot" \
  --libs "$sdk" --strip strip --appimage-runtime "$APPIMAGE_RUNTIME"
```

The packager writes archives and SHA-256 files under `dist/` or the path passed with `--out`. Linux uses the same directory for the archive and AppImage. Its executable loads bundled libraries from `$ORIGIN/lib`. The system supplies the Vulkan loader and GPU driver.

## Testing

The thirteen CTest suites cover controls, viewport math, timing, the translation report, CD audio, Practice setup, the game's memory, the interpreter fallback, crash logs, typography, bindings, vibration and option selection. To exercise a packaged build, extract it into a clean directory. Install the Python `jsonschema` module for schema validation and save the [launcher schema](https://recomplauncher.com/schema/recomplauncher.json) locally. Use isolated data folders for integration tests.

```bash
install_dir="/path/to/extracted/package"
app="$install_dir/AppRun"
disc="/games/UT.chd"
base=$(mktemp -d)
python3 tools/test_package.py "$install_dir" "$disc" --schema /path/to/schema.json --window
python3 tools/test_options.py "$app" "$disc"
python3 tools/test_transitions.py "$app" "$disc"
python3 tools/test_pause.py "$app" "$disc"
RECOMPLAUNCHER_DATA="$base/sticks" "$app" --game "$disc" --quick --wide --60fps \
  --bots default --dual-stick --test-sticks --rtc-seed 1 --max-frames 2320 \
  --no-audio --rumble 0 > "$base/sticks.log" 2>&1
python3 tools/test_controls.py "$base/sticks.log"
```

Omit `--window` from the package test for a headless manifest and disc check. The other tests render the game. The input test expects a free first controller port.

The soak test looks for the kind of fault that takes minutes of play to end a match. It limits the stack on Linux to 1 MB, reads the progress lines of the session log and fails if any game code ran without a translation or if a map was never played. With `--tournament` it climbs from the original menus to Curse on the Deathmatch ladder with a fresh card, and holds the sticks still through `--test-neutral` while the player fires and respawns. The other form needs the `soak` fixture described below.

```bash
python3 tools/test_soak.py "$app" "$disc" --tournament
```

<details>
<summary>Graphics, clock, audio and multiplayer regression tests</summary>

Use the same Bash variables as above. Use a separate profile for each run.

```bash
run_utdc_case() {
  local name=$1
  shift
  RECOMPLAUNCHER_DATA="$base/$name" "$app" --game "$disc" --quick --wide \
    --dual-stick --normal-y --no-audio --rumble 0 "$@" > "$base/$name.log" 2>&1
}
run_utdc_case narrow --resolution 2160 --4-3 --60fps --screenshot-at 1850 --max-frames 1900
run_utdc_case wide --resolution 2160 --60fps --benchmark --screenshot-at 1850,2430 --max-frames 2460
python3 tools/test_viewport.py "$base/narrow/captures/screenshot-000.ppm" \
  "$base/wide/captures/screenshot-000.ppm" "$base/wide/captures/screenshot-001.ppm"
run_utdc_case fixed --resolution 720 --60fps --test-sticks --benchmark --max-frames 2650
run_utdc_case free --resolution 720 --frame-rate unlocked --no-vsync --test-sticks --benchmark --max-frames 5050
python3 tools/test_clock.py "$base/fixed.log" "$base/free.log"
# To check an external frame limit, set one below your display's refresh
# rate (for example, 75 FPS at 120 Hz) and run the same check with VSync.
run_utdc_case limited --resolution 720 --frame-rate unlocked --vsync --test-sticks --benchmark --max-frames 3270
python3 tools/test_clock.py "$base/fixed.log" "$base/limited.log"
RECOMPLAUNCHER_DATA="$base/music" "$app" --game "$disc" --quick --60fps \
  --rtc-seed 1 --volume 0 --rumble 0 --max-frames 2320 --wav "$base/play.wav"
PYTHONPATH="$PWD/.local/dreamcomp/engine/tools/dcdisc" python3 tools/test_music.py "$disc" "$base/play.wav"
```

The optional SDL fixtures attach virtual devices. Disconnect physical controllers first and keep each fixture in a separate build directory. The following commands illustrate the end-of-match, Auto Aim, weapon key, Slope Look and soak tests. Auto Aim needs a fresh profile for each pair of runs. The weapon key test ends with `Weapon keys: passed` and the Slope Look test with `Slope Look: off passed at 60`. The soak fixture plays match after match on the maps you name with a random pad.

```bash
for probe in devices auto_aim end_match two_players weapon_keys slope_look rumble_game soak; do
  cmake -G Ninja -S . -B ".local/$probe" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PROJECT_UnrealDC_INCLUDE="$PWD/tests/$probe.cmake"
  cmake --build ".local/$probe" --target utdc_boot -j 8
done
common=(--game "$disc" --rtc-seed 1 --60fps --resolution 720 --windowed
        --unthrottled --present-mode immediate --no-audio --rumble 0)
rumble=(--game "$disc" --rtc-seed 1 --60fps --resolution 720 --windowed
        --unthrottled --present-mode immediate --no-audio --quick --bots 0 --max-frames 2550)
RECOMPLAUNCHER_DATA="$base/recoil" .local/rumble_game/utdc_boot "${rumble[@]}"
UTDC_EXPECT_MUTE=1 RECOMPLAUNCHER_DATA="$base/muted" .local/rumble_game/utdc_boot "${rumble[@]}" --rumble 0
UTDC_TEST_COMBAT=1 RECOMPLAUNCHER_DATA="$base/combat" .local/rumble_game/utdc_boot \
  --game "$disc" --rtc-seed 1 --60fps --resolution 720 --windowed --unthrottled \
  --present-mode immediate --no-audio --quick --bots 7 --benchmark --max-frames 5400
for mode in off on mouse; do
  UTDC_AIM_TEST="$mode" RECOMPLAUNCHER_DATA="$base/$mode" UTDC_AIM_SETUP=1 \
    .local/auto_aim/utdc_boot "${common[@]}" --menu --max-frames 3450
  UTDC_AIM_TEST="$mode" RECOMPLAUNCHER_DATA="$base/$mode" \
    .local/auto_aim/utdc_boot "${common[@]}" --quick --max-frames 2040
done
for rate in original 60 unlocked; do
  pace=(--unthrottled)
  if [[ $rate == unlocked ]]; then pace=(--no-vsync); fi
  RECOMPLAUNCHER_DATA="$base/weapons-$rate" .local/weapon_keys/utdc_boot --game "$disc" --rtc-seed 1 \
    --frame-rate "$rate" "${pace[@]}" --resolution 720 --windowed --present-mode immediate \
    --no-audio --rumble 0 --quick --bots 0 --max-frames 14000
  for mode in off on pad; do
    UTDC_SLOPE_TEST="$mode" RECOMPLAUNCHER_DATA="$base/slope-$mode-$rate" .local/slope_look/utdc_boot \
      --game "$disc" --rtc-seed 1 --frame-rate "$rate" "${pace[@]}" --resolution 720 --windowed \
      --present-mode immediate --no-audio --rumble 0 --quick --bots 0 --max-frames 20000
  done
done
for probe in devices end_match; do
  args=(--menu --bots 0 --max-frames 3560)
  if [[ $probe == end_match ]]; then args=(--menu --bots 7 --max-frames 9000); fi
  RECOMPLAUNCHER_DATA="$base/$probe-keys" ".local/$probe/utdc_boot" "${common[@]}" "${args[@]}"
  UTDC_TEST_PAD=1 RECOMPLAUNCHER_DATA="$base/$probe-pad" \
    ".local/$probe/utdc_boot" "${common[@]}" "${args[@]}"
done
run_utdc_split() {
  local name=$1
  shift
  RECOMPLAUNCHER_DATA="$base/$name" .local/two_players/utdc_boot \
    --config "$PWD/game/utdc-us.toml" --disc "$disc" --window --menu \
    --no-audio --present-mode immediate --rtc-seed 1 --60fps "$@"
}
frames=2150,2300,2340,2350,2450,2590,2650,2740,2810,2910,3020,3090
run_utdc_split reference --4-3 --resolution 720 --screenshot-at "$frames" --max-frames 3100
run_utdc_split wide --wide --resolution 720 --screenshot-at "$frames" --max-frames 3100
run_utdc_split uhd --wide --resolution 2160 --screenshot-at 2150,2340,2450,2650,2810,2940 --max-frames 3040
python3 tools/test_split.py "$base/reference" "$base/wide" --uhd "$base/uhd"
python3 tools/test_soak.py .local/soak/utdc_boot "$disc" --frames 100000
python3 tools/test_soak.py .local/soak/utdc_boot "$disc" --rate unlocked --seed 2 --frames 60000 \
  "dm-Codex-dc?numbots=5?dif=5?sl=0?tl=1" "ctf-Face-dc?game=botpack.ctfgame?numbots=7?dif=5?sl=0?tl=1"
```

</details>

## Credits and license

**Unreal Tournament DC Recomp** is an unofficial fan project by **DJ Ultra64**. The port uses [dreamcomp](https://github.com/danielgomesvieira2000/dreamcomp/tree/2f7b7c333e1600ba70c506b86ae1789edf8d5447), SDL3, Vulkan and libchdr. See the [RecompLauncher developer guide](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md) for the integration format.

The port source is distributed under [GPL-2.0](LICENSE). Portable packages include third-party notices under `licenses/`. The game, trademarks and original content belong to their respective owners. This project has no official affiliation with the original developers or publishers.

The source tree excludes the disc, extracted executable, generated translations, game assets and player data. A built executable contains machine-translated game code and requires the matching disc image. Keep local dumps, generated C++, recordings and build outputs out of source contributions.
