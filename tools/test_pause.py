"""Hold Babylon's pause menu beyond the old stack overflow, then resume."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

SEQUENCE = ("start@550,a@650,a@730,a@810,a@890,a@970,a@1050,up@1130,"
            "a@1210,start@2250,a@5350")


def paused(path):
    # Count white letters in the fixed "Paused player 1" header.
    # Both the animated backdrop and the damage flash can be bright red.
    with path.open("rb") as image:
        if image.readline().strip() != b"P6":
            raise ValueError("expected an RGB screenshot")
        width, height = map(int, image.readline().split())
        if image.readline().strip() != b"255":
            raise ValueError("expected 8-bit RGB")
        data = image.read()
    if len(data) != width * height * 3:
        raise ValueError("incomplete screenshot")
    if (width, height) != (1280, 720):
        raise ValueError("unexpected size")
    white = sum(min(data[i:i+3]) > 156 for y in range(75, 121)
                for i in range((y * width + 455) * 3, (y * width + 825) * 3, 3))
    return white > 1500


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    args = parser.parse_args()
    if os.name == "posix":
        import resource
        for key, limit in ((resource.RLIMIT_STACK, 1536 * 1024), (resource.RLIMIT_CORE, 0)):
            _, hard = resource.getrlimit(key)
            resource.setrlimit(key, (limit if hard < 0 else min(hard, limit), hard))
    with tempfile.TemporaryDirectory(prefix="utdc-pause-") as folder:
        root = Path(folder)
        run = subprocess.run([
            args.program.absolute(), "--game", args.game.absolute(), "--windowed",
            "--no-audio", "--rumble", "0", "--test-sticks", "--60fps", "--unthrottled",
            "--present-mode", "immediate", "--resolution", "720", "--rtc-seed", "1",
            "--press", SEQUENCE, "--screenshot-at", "2100,2400,5200,5650", "--max-frames", "5700"
        ], env={**os.environ, "RECOMPLAUNCHER_DATA": folder}, cwd=root, timeout=240,
           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if run.returncode or b"stop: frame limit" not in run.stdout:
            raise SystemExit(f"pause run failed ({run.returncode})\n{run.stdout[-450:].decode(errors='replace')}")
        states = [paused(p) for p in sorted((root / "captures").glob("*.ppm"))]
        if states != [False, True, True, False]:
            raise SystemExit(f"incorrect pause or resume: {states}")
        print("Babylon OK: gameplay, long pause, Continue, gameplay")


if __name__ == "__main__":
    main()
