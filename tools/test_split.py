"""Check both local cameras in a two-player test build. See README.md."""

import argparse
from pathlib import Path
from statistics import mean

from test_viewport import read_ppm


def capture(root, index):
    return read_ppm(root / "captures" / f"screenshot-{index:03d}.ppm")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def compare(reference, wide):
    ow, h, original = capture(reference, 0)
    w, nh, expanded = capture(wide, 0)
    require(h == nh and abs(3 * ow - 4 * h) < 3 and abs(9 * w - 16 * h) <= 4,
            "need 4:3 and 16:9 at the same height")
    pad = (w - ow) // 2
    step = h // 80
    for half in range(2):
        top, bottom = half * h // 2, (half + 1) * h // 2
        samples = [(3 * (y * ow + x), 3 * (y * w + pad + x))
                   for x in range(ow // 20, ow * 19 // 20, step)
                   for y in range(top + h // 16, bottom - h // 16, step)
                   if x < ow // 3 or x > ow * 2 // 3]

        def error(dx, dy):
            off = 3 * (dy * w + dx)
            return mean(abs(original[a + c] - expanded[b + c + off])
                        for a, b in samples for c in range(3))

        delta, x, y = min((error(x, y), x, y) for x in range(-6, 3) for y in range(-2, 3))
        print(f"P{half+1}: offset ({x},{y}), mean RGB error {delta:.3f}")
        require(abs(y) <= 1 and delta < 6, "the centre changed")
    # Omit the two pause-menu screenshots, where the whole screen is one menu.
    for n in (0, 1, 2, 3, 4, 5, 8, 9, 10, 11):
        width, height, image = capture(wide, n)
        require((width, height) == (w, h), f"wrong size at {n}")
        for top in (0, h // 2):
            for left in (0, w - pad):
                rate = coverage(w, image, left, top, pad, h // 2, step)
                require(rate > .93, f"blank side at {n}, ({left}, {top}), coverage {rate:.2%}")


def coverage(w, data, left, top, width, height, step):
    indices = (3 * (w * y + x)
               for y in range(top, top + height, step)
               for x in range(left, left + width, step))
    return mean(sum(data[i:i + 3]) > 0 for i in indices)


def check_uhd(folder):
    for n in (0, 1, 2, 4, 5):
        w, h, image = capture(folder, n)
        require((w, h) == (3840, 2160), "expected UHD capture")
        sides = [coverage(w, image, x, y, 480, 1080, 16)
                 for y in (0, 1080) for x in (0, 3360)]
        require(min(sides) > .96, f"4K blank margin at {n}, coverage {min(sides):.2%}")

    def red(left, top):
        points = (3 * (w * y + x) for y in range(top, top + 1080, 9)
                  for x in range(left, left + 480, 9))
        return mean(image[i] - max(image[i + 1], image[i + 2]) > 42 for i in points)

    # With the shorter map load P1 takes the first hit, in the upper viewport.
    tint = [red(x, y) for y in (0, 1080) for x in (0, 3360)]
    print("Red margins P1 and P2", [f"{f:.2%}" for f in tint])
    require(min(tint[:2]) > .75 and max(tint[2:]) < .15, "damage tint crossed viewports")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("wide", type=Path)
    parser.add_argument("--uhd", type=Path)
    args = parser.parse_args()
    compare(args.reference, args.wide)
    if args.uhd:
        check_uhd(args.uhd)
    print("Split-screen OK")
