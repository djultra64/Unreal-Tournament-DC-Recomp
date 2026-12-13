"""Extract the verified NTSC-U game executable for the static translation profile."""

import argparse
import hashlib
from pathlib import Path
from tempfile import NamedTemporaryFile

from dcdisc import open_image
from dcdisc.iso9660 import Iso9660


ROOT = Path(__file__).resolve().parents[1]
EXPECTED_SHA256 = "7da438734ab69aa823033da43dcada5c2f7a281f7e078d20189d7373a710adb3"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Dreamcast GDI, CHD or CUE")
    args = parser.parse_args()
    with open_image(str(args.disc.resolve())) as image:
        binary = Iso9660(image).read_path("UTDC.BIN")
    digest = hashlib.sha256(binary).hexdigest()
    if digest != EXPECTED_SHA256:
        parser.exit(1, f"Unexpected SHA-256 for UTDC.BIN: {digest}\n")

    dest = ROOT / ".local" / "disc-files" / "UTDC.BIN"
    dest.parent.mkdir(parents=True, exist_ok=True)
    temp = NamedTemporaryFile(dir=dest.parent, delete=False)
    try:
        with temp:
            temp.write(binary)
        Path(temp.name).replace(dest)
    finally:
        Path(temp.name).unlink(missing_ok=True)
    print(f"{dest} ({len(binary)} bytes, SHA-256 {digest})")


if __name__ == "__main__":
    main()
