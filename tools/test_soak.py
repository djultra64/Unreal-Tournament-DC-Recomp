"""Play bot matches on a small stack and check that no guest code is left untranslated.

A tests/soak.cmake build plays match after match on the map URLs you name, with
a random pad. With --tournament any build climbs from the original menus to
Curse on the Deathmatch ladder instead, and the player only fires and respawns.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

CURSE = "dm-Curse-dc?numbots=7?dif=7?sl=15?tl=0"
# New Game, Continue, Brock, Deathmatch, then Agony down to Curse (DM9).
LADDER = ("start@270,down@335,a@400,a@465,up@530,a@595,a@690,a@785,"
          "down@880,down@945,down@1010,a@1075")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("urls", nargs="*", help="map URLs, played in turn (default: Curse with seven bots)")
    parser.add_argument("--tournament", action="store_true", help="play Curse on the Deathmatch ladder")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--frames", type=int, default=30000)
    parser.add_argument("--stack", type=int, default=1024, help="KB, POSIX only")
    parser.add_argument("--rate", choices=("fast", "60", "unlocked", "original"), default="fast",
                        help="fast is 60 FPS without pacing")
    args = parser.parse_args()
    if args.tournament and args.urls:
        parser.error("the ladder picks the map")
    if args.frames < 3000:
        parser.error("allow at least 3000 frames for startup and play")
    # Well below what either system reserves for the game thread.
    if os.name == "posix":
        import resource
        for key, limit in ((resource.RLIMIT_STACK, args.stack * 1024), (resource.RLIMIT_CORE, 0)):
            _, hard = resource.getrlimit(key)
            resource.setrlimit(key, (limit if hard < 0 else min(hard, limit), hard))
    rate = {"fast": ["--60fps", "--unthrottled"], "60": ["--60fps"], "unlocked": ["--frame-rate", "unlocked"],
            "original": ["--frame-rate", "original"]}[args.rate]
    urls = args.urls or [CURSE]
    if args.tournament:
        mode = ["--menu", "--unlock-all", "--test-neutral", "--benchmark", "--press", LADDER,
                "--rtc-seed", str(args.seed)]
    else:
        mode = ["--quick", "--rtc-seed", "1"]
    with tempfile.TemporaryDirectory(prefix="utdc-soak-") as folder:
        run = subprocess.run([
            args.program.absolute(), "--game", args.game.absolute(), "--windowed", "--no-audio",
            "--rumble", "0", *rate, "--present-mode", "immediate", "--resolution", "720", *mode,
            "--max-frames", str(args.frames)
        ], env={**os.environ, "RECOMPLAUNCHER_DATA": folder, "UTDC_SOAK_URLS": " ".join(urls),
                "UTDC_SOAK_SEED": str(args.seed), "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS": "1"}, cwd=folder,
           timeout=60 + args.frames / 20, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        report = Path(folder) / "logs/latest.log"
        report = report.read_text(errors="replace") if report.exists() else ""
    output = run.stdout.decode(errors="replace")
    print("\n".join(line for line in output.splitlines() if "oak" in line))
    # The depth of the stack and the map, as a player's log would show them.
    lines = re.findall(r"^running: frame \d+, \d+ renders, .*, stack (\d+) KB, .*, map (\S+)$", report, re.M)
    matches = [(int(stack), url.partition("?")[0].lower()) for stack, url in lines if url != "none"]
    deepest = max((stack for stack, _ in matches), default=0)
    if run.returncode or "stop: frame limit" not in output:
        raise SystemExit(f"soak failed ({run.returncode}), stack {deepest} KB\n{output[-450:]}")
    expected = {CURSE.partition("?")[0].lower()} if args.tournament else {u.partition("?")[0].lower() for u in urls}
    # A tied CTF match goes on until the next capture, so give those maps a run each.
    played = {url for _, url in matches}
    if len(matches) < 3 or played != expected:
        raise SystemExit(f"not played: {', '.join(sorted(expected - played)) or 'the match'}, "
                         f"also seen: {', '.join(sorted(played - expected)) or 'nothing'}\n{report[:900]}")
    missed = re.search(r"^untranslated call targets: (\d+)\n(?:0x.*\n)*", report, re.M)
    if not missed or missed[1] != "0":
        raise SystemExit(f"soak reached code without a translation, stack {deepest} KB\n{missed and missed[0]}")
    print(f"Soak OK: {len(played)} map(s), {args.frames} frames, seed {args.seed}, {args.rate}, stack {deepest} KB")


if __name__ == "__main__":
    main()
