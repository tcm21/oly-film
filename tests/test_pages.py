"""plugin/filmlook/pages.c, the rows on the E-P2's Picture Mode pages, in the GDB simulator with the camera's own menu and settings
code around them (tests/sim/pages/): cut from the stock image with menurow.py's lists in it, and from the image on the camera now, on
which a new plugin runs from the card first. It skips without them."""

import hashlib
import re
import shutil
import subprocess
import tomllib

import pytest
from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain, stock_image

from looklab import looks
from olyfw import cameras, container, menurow, plugin

FILMLOOK = ROOT / "plugin" / "filmlook"
BASE = cameras.load("ep2").base
END = 0x6F4EF77C  # what is in RAM when the plugin starts, up to the plugin's room
# what the harness calls (entry.S), docs/notes/ep2/21-looks-by-picture-mode.md
CAMERA = {"settings": 0x6F1C09DE, "lists": 0x6F3C48BC, "copies": 0x6F3BD43A, "page_run": 0x6F40B95E,
          "page_enter": 0x6F40BC0A, "page_note": 0x6F40BCC7}
# the English and the Japanese texts: where block 1 is for each, and the part with the table and the strings
TEXTS = {"en": (0xAFBF4660, 0x2C0000, 0x2D0000), "ja": (0xAFCA1E60, 0x290000, 0x2A0000)}


def built() -> list[bytearray]:
    blocks = [bytearray(b.body) for b in container.unpack(stock_image()).blocks]
    menurow.apply(blocks[0], blocks[1])
    return blocks


def flashed() -> list[bytearray]:
    """The image on the camera, by its hash in camera.toml, from the flash tests beside the repository."""
    want = tomllib.loads((ROOT / "cameras" / "ep2" / "camera.toml").read_text(encoding="utf-8"))["known"]["image"]["sha256"]
    for path in sorted((ROOT.parent / "flashtest" / "ep2").glob("*/DCOLYMP/E0709999.BIN"), reverse=True):
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() == want:
            return [bytearray(b.body) for b in container.unpack(data).blocks]
    pytest.skip("the image on the camera is not in ../flashtest/ep2")


@needs_toolchain
@pytest.mark.parametrize("image", [built, flashed], ids=["built", "flashed"])
@pytest.mark.parametrize("count", [1, 8, 25])
def test_the_rows_in_the_cameras_menu(tmp_path, count, image):
    blocks = image()
    source = tmp_path / "pages"
    source.mkdir()
    for path in FILMLOOK.glob("*.[ch]"):
        if path.name not in ("grain.c", "preview.c", "osdname.c", "osdtext.c", "panel.c", "main.c"):
            shutil.copy(path, source)
    shutil.copy(FILMLOOK / "main.c", source / "main.inc")
    (source / "harness.c").write_text(f"#define LOOKS {count}\n" + (SIM / "pages" / "harness.c").read_text()
                                      .replace('#include "main.c"', '#include "main.inc"'))
    hooks = tomllib.loads((FILMLOOK / "plugin.toml").read_text(encoding="utf-8"))["hooks"]
    hooks = [h for h in hooks if h not in ("queue_send", "img_exec", "img_block_convert")]  # panel.c's and grain.c's
    (source / "plugin.toml").write_text(f"hooks = {hooks}\n".replace("'", '"'))
    entry = (SIM / "pages" / "entry.S").read_text()
    parts = {"main": blocks[0][: END - BASE], **{n: blocks[1][lo:hi] for n, (_, lo, hi) in TEXTS.items()}}
    for name, data in parts.items():
        (tmp_path / f"{name}.bin").write_bytes(data)
        entry = entry.replace(f'"{name}.bin"', f'"{tmp_path / name}.bin"')
    (source / "entry.S").write_text(entry)
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place", "-Wl,--wrap=oly_hook_install",
        f"-Wl,--section-start=.fw.main=0x{BASE:x}", *(f"-Wl,--section-start=.fw.{n}=0x{ram + lo:x}" for n, (ram, lo, _) in TEXTS.items()),
        *(f"-Wl,--defsym=camera_{n}=0x{a:x}" for n, a in CAMERA.items())))
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-alias", "0x6f180000,0x600000,0xaf180000", "--memory-region", "0x60200000,0x300000",
                          "--memory-region", "0xafe00000,0x200000", "--memory-region", "0x99200000,0x1000", str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/pages/harness.c)\n{run.stdout}{run.stderr}"


def test_there_is_room_for_every_look():
    source = (FILMLOOK / "pages.c").read_text(encoding="utf-8")
    numbers = {name: [int(n) for n in re.findall(r"\d+", body)] for name, body in
               re.findall(r"static const uint16_t (pg_\w+)\[[^]]*\] = \{([^}]*)\}", source)}
    count = len(looks.load()) - 1  # without OFF
    assert len(numbers["pg_text"]) == len(set(numbers["pg_text"])) == count
    assert len(numbers["pg_element"]) == len(set(numbers["pg_element"])) == count + 1
    # not the labels, OFF or the grain's names, nor the grain's elements
    assert not set(numbers["pg_text"]) & {304, 305, 103, 325, 176, 324}
    assert not set(numbers["pg_element"]) & set(range(3992, 3996))
    assert all(len(x.menu) <= 8 for x in looks.load())
