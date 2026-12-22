"""olyfw: build the E-P2 film-look plugin and firmware image.

    uv run olyfw build --stock <OLY_E_070_1302_0000_0000.BIN> [--out out]
    uv run olyfw plugin [--name keyprobe] [--out out/plugin]
    uv run olyfw check out/card/DCOLYMP/E0709999.BIN --stock <stock .BIN>

`build` writes out/card/ (the files for the SD card) and out/plugin/ (FILMFX.BIN, also usable as
FILMDEV.BIN), then compares the results with the builds that passed on the camera (KNOWN).
"""

import argparse
import os
import shutil
import subprocess
from pathlib import Path

from . import cameras, image, plugin, toolchain

ROOT = Path(__file__).resolve().parents[1]
PLUGIN_DIR = ROOT / "plugin" / "filmlook"
def wsl_path(p: Path) -> str:
    p = p.resolve()
    if not p.drive.endswith(":"):
        raise SystemExit(f"{p}: not on a drive letter, WSL cannot reach it as /mnt/<drive>")
    return f"/mnt/{p.drive[0].lower()}/" + "/".join(p.parts[1:])


def build_plugin(out: Path, name: str | None = None, cam: cameras.Camera | None = None) -> Path:
    cam = cam or cameras.load()
    name = name or cam.plugin
    tc = toolchain.find()
    if tc:
        return plugin.build(ROOT / "plugin" / name, out, tc, plugin.arch_dir(cam.id))
    if os.name != "nt" or not shutil.which("wsl"):
        raise SystemExit("no mn10300-elf toolchain: set EP2_TOOLCHAIN to its prefix (see README.md)")
    distro = os.environ.get("EP2_WSL_DISTRO")
    print("no Windows toolchain: building the plugin in WSL" + (f" ({distro})" if distro else ""))
    cmd = ["wsl", *(["-d", distro] if distro else []), "--cd", wsl_path(ROOT), "--",
           "python3", "-m", "olyfw", "--camera", cam.id, "plugin", "--name", name, "--out", wsl_path(out)]
    if subprocess.run(cmd).returncode:
        raise SystemExit("the plugin build in WSL failed")
    return out / "FILMFX.BIN"


def compare(cam: cameras.Camera, name: str, data: bytes) -> None:
    if name not in cam.known:
        print(f"{name:6} sha256 {image.sha256(data)}  (no camera-tested build of {cam.name} on record)")
        return
    want, test = cam.known[name]
    got = image.sha256(data)
    print(f"{name:6} sha256 {got}  " + (f"identical to the {test} build" if got == want else f"differs from the {test} build"))


def main() -> None:
    ap = argparse.ArgumentParser(prog="olyfw", description=__doc__.splitlines()[0])
    ap.add_argument("--camera", default=cameras.DEFAULT, help=f"one of: {', '.join(cameras.available())} (default {cameras.DEFAULT})")
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build", help="plugin + firmware image + card folder")
    b.add_argument("--stock", type=Path, required=True, help="the camera's stock .BIN (E-P2: OLY_E_070_1302_0000_0000.BIN)")
    b.add_argument("--out", type=Path, help="default out/, or out/<id> for a camera other than the E-P2")
    p = sub.add_parser("plugin", help="the plugin only")
    p.add_argument("--name", default=None,
                   help="a directory of plugin/ (default: the camera's own plugin); any but filmlook is a card diagnostic (keyprobe)")
    p.add_argument("--out", type=Path, help="default plugin/ in the camera's out folder, or out/<name>")
    c = sub.add_parser("check", help="check a built image: loader, plugin, menu rows (E-P2), all else stock")
    c.add_argument("image", type=Path)
    c.add_argument("--stock", type=Path, required=True)
    c.add_argument("--plugin", type=Path, help="default plugin/FILMFX.BIN in the camera's out folder")
    a = ap.parse_args()
    try:
        cam = cameras.load(a.camera)
    except cameras.UnknownCamera as e:
        raise SystemExit(str(e))
    home = ROOT / "out" if cam.id == cameras.DEFAULT else ROOT / "out" / cam.id

    if a.cmd == "plugin":
        name = a.name or cam.plugin
        out = a.out or (home / "plugin" if name == cam.plugin else ROOT / "out" / name)
        print(build_plugin(out.absolute(), name, cam))
        return
    if a.cmd == "check":
        from . import check
        data = a.image.read_bytes(), a.stock.read_bytes(), (a.plugin or home / "plugin" / "FILMFX.BIN").read_bytes()
        if cam.id in image.MENU_STEPS:
            check.run(*data)
        else:
            check.run_plain(*data, cam)
        return
    out = (a.out or home).absolute()
    payload = build_plugin(out / "plugin", None, cam).read_bytes()
    try:
        fw, report = image.build(a.stock.read_bytes(), payload, cam)
    except image.ImageError as e:
        raise SystemExit(str(e))
    print("\n".join(report))
    card = out / "card"
    if card.exists():
        shutil.rmtree(card)
    card.mkdir(parents=True)
    (card / cam.update_file).parent.mkdir(parents=True)
    (card / cam.update_file).write_bytes(fw)
    own = cam.dir / "FILMFX.CFG"  # a camera with settings of its own
    shutil.copy(own if own.is_file() else ROOT / "card" / "FILMFX.CFG", card / "FILMFX.CFG")
    print(f"card folder: {card}")
    compare(cam, "plugin", payload)
    compare(cam, "image", fw)


if __name__ == "__main__":
    main()
