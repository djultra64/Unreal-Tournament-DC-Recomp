"""Compare Babylon screenshots from two --60fps runs with --rtc-seed 1.

Use the quick-start sequence and --screenshot-at 1850 on the reference run
(--uhd --4-3). Use --uhd --wide --benchmark --screenshot-at 1850,2380 on
the second run. The optional third image checks the damage tint at 2380.
"""

import argparse
from pathlib import Path
from statistics import mean


def read_ppm(path):
    with path.open("rb") as file:
        magic = file.readline().strip()
        w, h = map(int, file.readline().split())
        maximum = file.readline().strip()
        data = file.read()
    if magic != b"P6" or maximum != b"255" or min(w, h) < 480 or len(data) != w * h * 3:
        raise ValueError(f"expected an unmodified game screenshot in P6 format: {path}")
    return w, h, data


def verify(reference, expanded, flash=None):
    old_w, h, original = read_ppm(reference)
    w, new_h, wide = read_ppm(expanded)
    if h != new_h or abs(3 * old_w - 4 * h) > 1 or abs(9 * w - 16 * h) > 4:
        raise ValueError("expected 4:3 and 16:9 render targets at matching heights")

    # The centre should match without scaling. Ignore the original overscan
    # and the static text prompt. Allow for PVR half-pixel registration.
    margin = (w - old_w) // 2
    step = h // 60
    samples = [
        (3 * (y * old_w + x), 3 * (y * w + margin + x))
        for y in range(h // 12, h * 11 // 12, step)
        for x in range(old_w // 20, old_w * 19 // 20, step)
        if not (old_w // 4 < x < old_w * 3 // 4 and h // 4 < y < h * 3 // 5)
    ]

    def error(dx, dy):
        offset = 3 * (dy * w + dx)
        return mean(abs(original[a + c] - wide[b + offset + c])
                    for a, b in samples for c in range(3))

    delta, x, y = min((error(x, y), x, y) for x in range(-5, 3) for y in range(-2, 3))
    if delta > 5 or abs(y) > 1:
        raise ValueError(f"centre mismatch, mean RGB error {delta:.2f} at offset ({x}, {y})")
    damage = None
    if flash:
        fw, fh, damage = read_ppm(flash)
        if (fw, fh) != (w, h):
            raise ValueError("the flash must be captured at the wide resolution")
    for side, edge in (("left", 0), ("right", w - margin)):
        indices = [3 * (row * w + col)
                   for row in range(0, h, step) for col in range(edge, edge + margin, step)]
        if mean(sum(wide[i:i + 3]) > 0 for i in indices) < 0.95:
            raise ValueError(f"black border on the {side}")
        if damage and mean(damage[i] - max(damage[i + 1:i + 3]) >= 40 for i in indices) < 0.80:
            raise ValueError(f"missing damage flash on the {side}")
    print(f"{old_w}x{h} -> {w}x{h}, offset ({x}, {y}), mean RGB error {delta:.2f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("expanded", type=Path)
    parser.add_argument("flash", type=Path, nargs="?")
    args = parser.parse_args()
    try:
        verify(args.reference, args.expanded, args.flash)
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")
