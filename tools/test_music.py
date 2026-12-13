"""Verify CD audio in a 60 FPS --quick --wav recording using the original disc.

Use a new RECOMPLAUNCHER_DATA directory, --rtc-seed 1 and --max-frames 2320.
Like prepare_game.py, this needs dreamcomp's dcdisc on PYTHONPATH. Nothing
from the disc is stored or distributed with the test.
"""

import argparse
import struct
import wave
from pathlib import Path

from dcdisc import open_image


def reference(disc, number, seconds):
    track = next((t for t in disc.tracks if t.number == number and not t.is_data), None)
    count = seconds * 75
    if track is None or track.sector_size != 2352 or track.sectors < 75 + count:
        raise ValueError(f"missing or incomplete audio track {number}")
    # Skip the first second. This portion of the track plays without any
    # sound effects before the first Start press or during Babylon setup.
    data = b"".join(disc.read_raw_sector(track.lba + i) for i in range(75, 75 + count))
    if not any(data):
        raise ValueError(f"silent source on track {number}")
    # NTSC-U defaults to AICA send level 9 (1/8), pan 16 on both external
    # inputs and master level 15. Truncate each signed input before summing.
    frame = struct.Struct("<hh")
    result = bytearray()
    for left, right in frame.iter_unpack(data):
        value = (left >> 3) + (right >> 3)
        result.extend(frame.pack(value, value))
    return result


def verify(image, recording):
    with wave.open(str(recording), "rb") as audio:
        if (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) != (2, 2, 44100):
            raise ValueError("expected stereo PCM16 at 44100 Hz")
        pcm = audio.readframes(45 * 44100)
    with open_image(str(image.resolve())) as disc:
        for number, name, seconds, earliest, latest in (
            (17, "menu", 1, 1, 5),
            (8, "Babylon", 2, 12, 32),
        ):
            sample = reference(disc, number, seconds)
            at = pcm.find(sample, earliest * 44100 * 4, (latest + seconds) * 44100 * 4)
            if at < 0 or at % 4:
                raise ValueError(f"{name}: track {number} missing or mixed incorrectly")
            print(f"{name}: track {number}, {len(sample)//4} matching stereo frames at {at//4}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("wav", type=Path)
    args = parser.parse_args()
    try:
        verify(args.disc, args.wav)
    except (ValueError, OSError, wave.Error) as error:
        parser.exit(1, f"{error}\n")
