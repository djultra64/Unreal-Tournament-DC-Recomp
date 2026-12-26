"""Validate a portable build, the manifest settings, disc and portable paths."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import tomllib
import zlib


def require(condition, message):
    if not condition:
        raise ValueError(message)


def inventory(root):
    return {f.relative_to(root): (f.stat().st_size, f.stat().st_mtime_ns)
            for f in root.rglob("*") if f.is_file()}


def test(install, disc, schema, window):
    manifest = json.loads((install / "recomplauncher.json").read_text(encoding="utf-8"))
    if schema:
        import jsonschema
        jsonschema.validate(manifest, json.loads(schema.read_text(encoding="utf-8")))
    require(manifest["format"] == 1, "manifest format")
    program = next(install / name for name in manifest["start"]["program"]
                   if (install / name).is_file())
    require(program.name == ("UnrealDC.exe" if os.name == "nt" else "AppRun"), "wrong OS")
    require(manifest["start"]["args"] == ["--game", "{input:game}"], "wrong start arguments")
    require(manifest["start"].get("opens") == "game", "missing Straight to Game support")
    prepare = manifest["prepare"]
    prepare_program = next((install / name for name in prepare["program"]
                            if (install / name).is_file()), None)
    require(prepare_program == program, "setup must use the packaged game executable")
    require(manifest["saves"] == ["{data}/user"], "VMU missing from backup")
    require(manifest["config"][0]["file"] == [{"path": "{data}/utdc.toml"}], "settings location")
    for key in ("saves", "logs", "captures"):
        rel = "user" if key == "saves" else key
        require(manifest["folders"][key] == [{"path": "{data}/" + rel}], "folder " + key)
    require(manifest["name"] == "Unreal Tournament DC Recomp", "unexpected title")
    require((install / "README.md").is_file() and (install / "LICENSE").is_file(), "missing documentation")
    snapshot = inventory(install)
    require(not (install / "recompdata").exists(), "package must not ship recompdata")
    for path in snapshot:
        require(path.suffix.lower() not in (".chd", ".gdi", ".bin", ".iso", ".vmu", ".ppm"),
                f"unexpected game or player file {path}")
    defaults = {}
    for setting in manifest["settings"]:
        require(any(c["set"] == setting["defaults"] for c in setting["choices"]),
                "unreachable default " + setting["id"])
        for choice in setting["choices"]:
            for key, value in choice["set"].items():
                tomllib.loads(f"{key} = {value}")
        defaults.update(setting["defaults"])
    require(defaults.get("vsync") == "true", "VSync must default to on")
    if disc.suffix.lower() == ".chd":
        digest = hashlib.sha256()
        crc = 0
        with disc.open("rb") as f:
            while block := f.read(2**20):
                digest.update(block)
                crc = zlib.crc32(block, crc)
        if digest.hexdigest() == "f90946602fdfd8ea06841e417c6ffe7aa8edf261d727916494fdcf627247105f":
            known = manifest["inputs"][0]["dumps"][0]
            require((known["size"], known["crc32"]) == (disc.stat().st_size, f"{crc:08x}"),
                    "manifest copy fingerprint")
    with tempfile.TemporaryDirectory(prefix="UTDC test ") as tmp:
        cwd = Path(tmp)
        data = cwd / "player data"
        env = {**os.environ, "RECOMPLAUNCHER": "1", "RECOMPLAUNCHER_MODE": "bigpicture",
               "RECOMPLAUNCHER_DATA": str(data)}
        for key in ("APPIMAGE", "APPDIR"):
            env.pop(key, None)
        if os.name == "nt":
            env["PATH"] = os.environ["SystemRoot"] + r"\System32"
        else:
            env["XDG_DATA_HOME"] = str(cwd / "xdg")

        def run(executable, args, *, image=disc, ok=True):
            resolved_args = [arg.replace("{input:game}", str(image)) for arg in args]
            p = subprocess.run([str(executable), *resolved_args], cwd=cwd, env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               timeout=90, text=True, encoding="utf-8", errors="replace")
            require((p.returncode == 0) if ok else p.returncode in (2, 3),
                    f"exit {p.returncode} {args}\n{p.stdout[-1600:]}")
            return p.stdout

        def start(*args, ok=True):
            return run(program, [*manifest["start"]["args"], *args], ok=ok)

        require("T15125N OK" in run(prepare_program, prepare["args"]), "setup failed to read UTDC.BIN")
        run(prepare_program, prepare["args"], image=cwd / "missing.chd", ok=False)
        start("--verify", "--frame-rate", "30", ok=False)
        start("--verify", "--resolution", "8192", ok=False)
        for invalid in ("8", "-1", "1x"):
            start("--verify", "--bots", invalid, ok=False)
        start("--verify", "--bots", "7", "--unlock-all")
        require(not data.exists(), "--verify wrote files")
        if window:
            def launch(*args):
                return start("--max-frames", "110", "--no-audio", "--screenshot-at", "80", *args)
            text = launch()
            cfg = data / "utdc.toml"
            require("drawing at 1920x1080" in text, "unexpected default resolution")
            require(tomllib.loads(cfg.read_text(encoding="utf-8")) ==
                    {k: tomllib.loads("x=" + v)["x"] for k, v in defaults.items()}, "default mismatch")
            vmu = data / "user/player1.vmu"
            require(vmu.stat().st_size == 131072, "missing VMU")
            require((data / "logs/latest.log").exists(), "log not in data")
            first = data / "captures/screenshot-000.ppm"
            require(first.exists(), "capture not in data")
            original = hashlib.sha256(first.read_bytes()).digest()
            edited = ('height = 1440\nwide = false\nfps = "unlocked"\ndual_stick = false\n'
                      'fullscreen = false\ninvert_y = true\nquick = true\nunknown_key = 7\n'
                      'bots = 7\nunlock = true\n')
            cfg.write_text("bots = 8\n", encoding="utf-8")
            start("--max-frames", "1", ok=False)
            cfg.write_text(edited, encoding="utf-8")
            text = launch()
            require("UTDC: 1440p 4:3 fps=unlocked classic invert-y windowed" in text and
                    "drawing at 1920x1440" in text and "bots=7 unlock=1 vsync=1" in text, "settings ignored")
            require((data / "logs/previous-1.log").exists(), "no previous log")
            require((data / "captures/screenshot-001.ppm").exists() and
                    hashlib.sha256(first.read_bytes()).digest() == original, "previous capture lost")
            # Launch from Desktop with the same disc and profile used in Big Picture.
            env["RECOMPLAUNCHER_MODE"] = "desktop"
            text = launch("--wide", "--resolution", "720", "--frame-rate", "original",
                          "--dual-stick", "--normal-y", "--menu", "--no-vsync", "--bots", "default", "--normal-progress")
            require("UTDC: 720p 16:9 fps=original dual normal-y windowed" in text and
                    "drawing at 1280x720" in text and "bots=-1 unlock=0 vsync=0" in text, "CLI overrides ignored")
            require(cfg.read_text(encoding="utf-8") == edited, "settings overwritten")
            cfg.write_text(edited + "vsync = false\n", encoding="utf-8")
            require("vsync=0" in launch(), "VSync preference ignored")
            require("vsync=1" in launch("--vsync"), "VSync override ignored")
            require(not (cwd / "xdg/dream-recomp").exists(), "wrote outside data")
            vmu.write_bytes(b"not a VMU")
            start("--max-frames", "1", ok=False)
            require(vmu.read_bytes() == b"not a VMU", "invalid VMU overwritten")
        require(inventory(install) == snapshot, "installed files modified")
    print(f"OK {program.name}: {len(defaults)} settings, {len(snapshot)} packaged files, "
          f"disc verified, window tests {window}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install", type=Path, help="fresh unpacked directory")
    parser.add_argument("disc", type=Path)
    parser.add_argument("--schema", type=Path, help="local copy of the official JSON schema")
    parser.add_argument("--window", action="store_true", help="also run short SDL/Vulkan tests")
    args = parser.parse_args()
    test(args.install.resolve(), args.disc.resolve(), args.schema, args.window)
