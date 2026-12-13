"""Check adjacent frames in Practice, Options and Controller on NTSC-U."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from test_viewport import read_ppm


def capture(program, disc, folder, keys, frames):
    times = ",".join(str(f) for f in frames)
    cmd = [program, "--game", disc, "--menu", "--windowed", "--resolution", "720",
           "--wide", "--60fps", "--no-audio", "--rumble", "0", "--rtc-seed", "1",
           "--unthrottled", "--present-mode", "immediate", "--press", keys,
           "--screenshot-at", times, "--max-frames", str(max(frames) + 32)]
    folder.mkdir()
    run = subprocess.run(cmd, cwd=folder, timeout=180, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT,
                         env={**os.environ, "RECOMPLAUNCHER_DATA": str(folder)})
    if run.returncode or b"stop: frame limit" not in run.stdout:
        raise RuntimeError(run.stdout[-900:].decode(errors="replace"))
    return {f: folder / "captures" / f"screenshot-{i:03d}.ppm" for i, f in enumerate(frames)}


def check(frames):
    failures = []
    for f, path in frames.items():
        w, h, pixels = read_ppm(path)
        if (w, h) != (1280, 720):
            raise ValueError(f"expected a 720p capture in {path}")

        # Red distinguishes the white/gold glyphs and grey pad from the
        # animated blue background. Keep margins for driver rounding.
        def ink(x1, y1, x2, y2, minimum):
            return sum(v >= minimum for y in range(y1, y2)
                       for v in pixels[3*(w*y+x1):3*(w*y+x2):3])

        header = ink(350, 27, 930, 114, 112)
        rows = ink(361, 249, 914, 515, 55)
        if 680 <= f <= 688 or 760 <= f <= 768 or 781 <= f <= 791:
            if header < 1800 or rows < 1200:
                failures.append((f, "incomplete Practice page"))
        if 1897 <= f <= 2268 and rows < 3000:
            failures.append((f, "empty Controller frame"))
        if 1902 <= f <= 1908 and ink(711, 370, 829, 463, 155) > 400:
            failures.append((f, "Options labels left over on player list"))
        if (1993 <= f <= 1998 or 2257 <= f <= 2261) and ink(468, 169, 808, 403, 99) < 18000:
            failures.append((f, "missing gamepad"))
        if f >= 2437 and header < 2000:
            failures.append((f, "missing title on return"))
    if failures:
        raise ValueError(f"menu transitions: {failures}")
    print(f"Transitions OK: {len(frames)} frames across seven menu sequences")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("disc", type=Path)
    args = parser.parse_args()
    program, disc = args.program.absolute(), args.disc.absolute()
    with tempfile.TemporaryDirectory(prefix="utdc-frames-") as tmp:
        practice = capture(program, disc, Path(tmp) / "practice", "start@550,a@650,a@730",
                           [f for start in (678, 758, 781) for f in range(start, start+11)])
        options = capture(program, disc, Path(tmp) / "options",
                          "start@550,down@640,down@730,down@820,a@910,down@1000,down@1090,"
                          "a@1180,b@1270,down@1360,a@1450,b@1540,up@1630,up@1720,"
                          "a@1900,a@1990,a@2080,b@2170,b@2260,b@2350,b@2440",
                          [f for start in (1897, 1987, 2257, 2437) for f in range(start, start+12)])
        check({**practice, **options})
