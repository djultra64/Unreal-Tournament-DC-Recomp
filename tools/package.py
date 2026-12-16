"""Package a portable build from the native executable without disc or player files."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = "Unreal-Tournament-DC-Recomp-v0.5.1-"
LINUX_LIBS = ["libSDL3.so.0", "libstdc++.so.6", "libgcc_s.so.1"]
WIN_LIBS = ["SDL3.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll", "libiconv-2.dll"]


def copy(source, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, dest)
    dest.chmod(0o644)


def notices(dream, stage):
    dest = stage / "licenses"
    shutil.copytree(ROOT / "packaging" / "licenses", dest)
    third = dream / "engine" / "third_party"
    copy(dream / "LICENSE", dest / "dreamcomp-GPL-2.0.txt")
    copy(dream / "THIRD_PARTY_NOTICES.md", dest / "dreamcomp-notices.md")
    copy(third / "tomlplusplus" / "LICENSE", dest / "tomlplusplus.txt")
    copy(third / "libchdr" / "LICENSE.txt", dest / "libchdr.txt")
    copy(third / "libchdr" / "deps" / "lzma-26.02" / "LICENSE", dest / "lzma.txt")


def stage_files(args, stage):
    copy(ROOT / "recomplauncher.json", stage / "recomplauncher.json")
    copy(ROOT / "README.md", stage / "README.md")
    copy(ROOT / "LICENSE", stage / "LICENSE")
    notices(args.dreamcomp, stage)
    if args.platform == "Windows":
        binary = stage / "UnrealDC.exe"
        for name in WIN_LIBS:
            copy(args.libs / name, stage / name)
        for dep in ("libiconv", "winpthreads", "mingw-w64-winpthreads", "libwinpthread"):
            source = args.libs.parent / "share" / "licenses" / dep
            if source.is_dir():
                shutil.copytree(source, stage / "licenses" / dep)
    else:
        binary = stage / "UnrealDC"
        for name in LINUX_LIBS:
            copy(args.libs / name, stage / "lib" / name)
        for name in ("AppRun", "unrealdc.desktop", "unrealdc.svg"):
            copy(ROOT / "packaging" / "linux" / name, stage / name)
        (stage / "AppRun").chmod(0o755)
        copy(args.appimage_runtime.with_name("LICENSE-type2-runtime"),
             stage / "licenses" / "AppImage-runtime.txt")
    copy(args.binary, binary)
    binary.chmod(0o755)
    if args.strip:
        subprocess.run([args.strip, "--strip-unneeded", str(binary)], check=True)
    manifest = json.loads((stage / "recomplauncher.json").read_text(encoding="utf-8"))
    if not any((stage / name).is_file() for name in manifest["start"]["program"]):
        raise ValueError("Missing RecompLauncher entry point")
    for file in stage.rglob("*"):
        if file.name.lower() in (".local", "recompdata", "disc", "utdc.toml") or \
                file.suffix.lower() in (".gdi", ".cue", ".chd", ".bin", ".iso", ".vmu", ".ppm"):
            raise ValueError(f"Private input or generated data in package: {file}")


def portable_owner(member):
    # Keep the build machine's login and group out of the public archive.
    member.uid = member.gid = 0
    member.uname = member.gname = ""
    return member


def archive(args, stage, dest):
    if args.platform == "Windows":
        path = dest / (stage.name + ".zip")
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=7) as z:
            for file in sorted(stage.rglob("*")):
                if file.is_file():
                    z.write(file, file.relative_to(stage).as_posix())
        return [path]
    tar = dest / (stage.name + ".tar.gz")
    with tarfile.open(tar, "w:gz", compresslevel=7) as t:
        t.add(stage, arcname=stage.name, filter=portable_owner)
    app = dest / (stage.name + ".AppImage")
    squash = dest / "image.squashfs"
    subprocess.run(["mksquashfs", str(stage), str(squash), "-noappend", "-all-root",
                    "-no-xattrs", "-comp", "gzip", "-quiet", "-no-progress"], check=True)
    with app.open("wb") as output:
        for file in (args.appimage_runtime, squash):
            with file.open("rb") as stream:
                shutil.copyfileobj(stream, output)
    app.chmod(0o755)
    return [tar, app]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--platform", choices=["Windows", "Linux"], required=True)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--libs", required=True, type=Path, help="MSYS2 UCRT64 bin or Linux SDK lib directory")
    parser.add_argument("--dreamcomp", type=Path, default=ROOT / ".local" / "dreamcomp")
    parser.add_argument("--out", type=Path, default=ROOT / "dist")
    parser.add_argument("--appimage-runtime", type=Path, help="Type 2 runtime beside LICENSE-type2-runtime")
    parser.add_argument("--strip", help="Path to the platform's strip executable")
    args = parser.parse_args()
    if args.platform == "Linux" and not args.appimage_runtime:
        parser.error("Linux requires --appimage-runtime")
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out) as scratch:
        temp = Path(scratch)
        stage = temp / (PREFIX + args.platform + "-x64")
        stage.mkdir()
        stage_files(args, stage)
        for path in archive(args, stage, temp):
            sha = hashlib.sha256(path.read_bytes()).hexdigest()
            target = args.out / path.name
            path.replace(target)
            print(f"{sha}  {target.name}")
            (args.out / (target.name + ".sha256")).write_text(
                f"{sha}  {target.name}\n", encoding="ascii", newline="\n"
            )


if __name__ == "__main__":
    main()
