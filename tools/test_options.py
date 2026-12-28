"""Exercise the in-game Options pages with a disposable RecompLauncher profile."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import tomllib


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    args = parser.parse_args()
    # Start, Options, Keyboard & Mouse, cancel, Video & Game, VSync, seven bots,
    # unlock, apply, Controller, Player 1, Button Bindings, 70% vibration, test, save.
    keys = ("start down down down a down down a down b down a down down down down "
            "right down left down right start up up a a a up up up up up "
            "left left left down a start").split()
    timeline = ",".join(f"{key}@{550+90*i}" for i, key in enumerate(keys))
    with tempfile.TemporaryDirectory(prefix="utdc-options-") as temp:
        root = Path(temp)
        cfg = root / "utdc.toml"
        cfg.write_text("unrelated = 23\n", encoding="utf-8")
        cmd = [args.program.absolute(), "--game", args.game.absolute(), "--menu", "--rtc-seed", "1",
               "--windowed", "--no-audio", "--rumble", "0", "--resolution", "720", "--60fps",
               "--unthrottled", "--present-mode", "immediate", "--press", timeline,
               "--max-frames", str(600 + 90 * len(keys))]
        result = subprocess.run(cmd, cwd=root, env={**os.environ, "RECOMPLAUNCHER_DATA": temp},
                                timeout=240, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        output = result.stdout.decode(errors="replace")
        require(result.returncode == 0 and "stop: frame limit" in output, output[-750:])
        require("fps=60 vsync=1" in output and
                ("Present: Vulkan FIFO" in output or "Present: DXGI synchronized" in output),
                "VSync not applied without changing FPS")
        actions = [line for line in output.splitlines() if line.startswith("Options: ")]
        require(actions[-3:] == ["Options: Keyboard and Mouse", "Options: Video and Game",
                                 "Options: Controller bindings"], f"wrong navigation {actions}")
        values = tomllib.loads(cfg.read_text(encoding="utf-8"))
        require(values.get("unrelated") == 23 and values.get("vsync") is True and
                values.get("bots") == 7 and values.get("unlock"),
                f"incorrect settings {values}")
        profile = (root / "user/controls-v2.txt").read_text().splitlines()
        require(len(profile) == 7 and len(profile[1].split()) == 13 and len(profile[2].split()) == 9 and
                profile[3].strip() == "weapons 30 31 32 33 34 35 36 37 38 39" and
                profile[4].strip() == "center 77 8" and profile[5:] == ["slope 0", "rumble 70"],
                "profile missing keyboard, controller, weapon, view or vibration settings")
        print("Options OK: cancel, save, VSync, seven bots, unlock, native controls and vibration")


if __name__ == "__main__":
    main()
