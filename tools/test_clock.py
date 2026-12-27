"""Check the in-game progression against a fixed-rate control run on the same map."""

import argparse
from pathlib import Path
import re


def read(path, *, realtime=False):
    text = path.read_text(encoding="utf-8", errors="replace")
    if realtime:
        # A limiter can slow both the game and the emulated clock equally.
        # Compare the cycle count with elapsed wall time, including startup.
        guest = re.search(r"^guest: ([\d.]+) s ", text, re.M)
        host = re.search(r"^host: ([\d.]+) s ", text, re.M)
        if not guest or not host or float(host[1]) <= 0:
            raise ValueError(f"{path}: missing end-of-run timing")
        speed = float(guest[1]) / float(host[1])
        if abs(speed - 1) > .01:
            raise ValueError(f"{path}: device ran at {speed:.3f}x real time")
    report = re.search(r"P1 since 1900: (\d+) updates ([\d.]+) game seconds, ([\d.]+) device seconds", text)
    if not report or int(report[1]) < 300 or float(report[3]) < 4:
        raise ValueError(f"{path}: run --quick --test-sticks until at least 4 device seconds after 1900")
    ratio = float(report[2]) / float(report[3])
    if ratio <= 0:
        raise ValueError(f"{path}: bad game clock")
    rates = [float(fps) for fps in re.findall(r"new renders in [\d.]+ s = ([\d.]+) fps", text)]
    if not rates:
        raise ValueError(f"{path}: missing --benchmark")
    steps = re.findall(r"player=0 dt=([\d.]+) sum=", text)
    return ratio, max(rates), sum(float(dt) < 0.00499 for dt in steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="log from --frame-rate 60")
    parser.add_argument("unlocked", type=Path, help="log from --frame-rate unlocked")
    parser.add_argument("--above-200", action="store_true", help="require activity above the old 5 ms floor")
    args = parser.parse_args()
    fixed, normal_max, _ = read(args.reference)
    unlocked, fastest, below_floor = read(args.unlocked, realtime=True)
    if normal_max > 61 or abs(fixed - 1.10) > 0.02:
        parser.error("expected the default Babylon 60 FPS control run")
    if args.above_200 and below_floor < 3:
        parser.error("need 3 samples below the original 5 ms engine minimum")
    if abs(fixed - unlocked) > 0.02:
        parser.error(f"game speed drift: {fixed:.4f} vs {unlocked:.4f}")
    print(f"Babylon clock OK: {fixed:.4f} vs {unlocked:.4f} game/device, "
          f"best 300 frames {fastest:.2f} FPS, {below_floor} samples below 5 ms")
