"""Play match after match with a random pad on a small stack (tests/soak.cmake build)."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

CURSE = "dm-Curse-dc?numbots=7?dif=7?sl=15?tl=0"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("urls", nargs="*", default=[CURSE], help="map URLs, played in turn")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--frames", type=int, default=30000)
    parser.add_argument("--stack", type=int, default=1024, help="KB, POSIX only")
    parser.add_argument("--rate", choices=("fast", "60", "unlocked"), default="fast")
    args = parser.parse_args()
    # Half of what the Windows build reserves for the game thread.
    if os.name == "posix":
        import resource
        for key, limit in ((resource.RLIMIT_STACK, args.stack * 1024), (resource.RLIMIT_CORE, 0)):
            _, hard = resource.getrlimit(key)
            resource.setrlimit(key, (limit if hard < 0 else min(hard, limit), hard))
    rate = {"fast": ["--60fps", "--unthrottled"], "60": ["--60fps"],
            "unlocked": ["--frame-rate", "unlocked"]}[args.rate]
    with tempfile.TemporaryDirectory(prefix="utdc-soak-") as folder:
        run = subprocess.run([
            args.program.absolute(), "--game", args.game.absolute(), "--quick", "--windowed",
            "--no-audio", "--rumble", "0", *rate, "--present-mode", "immediate",
            "--resolution", "720", "--rtc-seed", "1", "--max-frames", str(args.frames)
        ], env={**os.environ, "RECOMPLAUNCHER_DATA": folder, "UTDC_SOAK_URLS": " ".join(args.urls),
                "UTDC_SOAK_SEED": str(args.seed)}, cwd=folder,
           timeout=60 + args.frames / 25, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = run.stdout.decode(errors="replace")
    print("\n".join(line for line in output.splitlines() if "oak" in line))
    if run.returncode or "stop: frame limit" not in output or "Soak: frame" not in output:
        raise SystemExit(f"soak failed ({run.returncode})\n{output[-450:]}")
    print(f"Soak OK: {args.frames} frames, seed {args.seed}, {args.rate}")


if __name__ == "__main__":
    main()
