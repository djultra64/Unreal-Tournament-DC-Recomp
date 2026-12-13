"""Check a Babylon quick-start log made with --60fps --dual-stick --test-sticks --max-frames 2320."""

import argparse
import math
import re
from pathlib import Path


def verify(log, inverted):
    if "Dual-stick: virtual SDL gamepad connected" not in log:
        raise ValueError("missing virtual SDL gamepad")
    counts = re.search(r"Dual-stick: (\d+) active game updates, (\d+) with all four axes", log)
    if not counts or int(counts[1]) < 285 or int(counts[2]) < 57:
        raise ValueError("not enough updates with simultaneous analog inputs")

    frames = {}
    for match in re.finditer(
        r"Dual-stick: frame=(\d+) player=0 .*?xyz=([^ ]+) pitch=(-?\d+) yaw=(-?\d+) axes=(\S+)",
        log,
    ):
        frame, xyz, pitch, yaw, axes = match.groups()
        x, y, _ = map(float, xyz.split(","))
        frames[int(frame)] = x, y, int(pitch), int(yaw), tuple(map(float, axes.split(",")))

    def at(frame):
        if frame not in frames:
            raise ValueError(f"missing P1 movement trace at frame {frame}")
        return frames[frame]

    def rotation(end, start):
        # Unreal may store signed angles or wrap at one complete revolution.
        return (end - start + 32768) % 65536 - 32768

    # Each 60-frame phase excites one axis, then all four, then neither stick.
    # Use actual position and view rotation to catch duplicate Maple inputs.
    x, y, pitch, yaw, _ = at(1950)
    sx, sy, sp, sh, _ = at(2010)
    fx, fy, fp, fh, _ = at(2070)
    _, _, hp, hh, _ = at(2130)
    ax, ay, ap, ah, _ = at(2190)
    bx, by, bp, bh, rest = at(2250)
    if sy - y < 20 or abs(sx - x) > 2 or sh != yaw or sp != pitch:
        raise ValueError("left X must strafe without turning")
    if fx - sx < 20 or abs(fy - sy) > 2 or fh != sh or fp != sp:
        raise ValueError("left Y must move forward without turning")
    if rotation(hh, fh) < 100 or hp != fp:
        raise ValueError("right X must change yaw independently")
    if rotation(ap, hp) * (-1 if inverted else 1) < 100 or ah != hh:
        raise ValueError("check right Y pitch and --invert-y")
    if math.hypot(bx - ax, by - ay) < 10 or not rotation(bp, ap) or not rotation(bh, ah):
        raise ValueError("movement and aim must work together")
    if not all(at(2220)[4]) or any(rest):
        raise ValueError("four axes must respond and return to rest")
    print(f"SDL3 OK: {counts[1]} active game updates, {counts[2]} with all four axes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--invert-y", action="store_true")
    args = parser.parse_args()
    try:
        verify(args.log.read_text(encoding="utf-8", errors="replace"), args.invert_y)
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")
