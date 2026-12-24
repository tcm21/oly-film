"""plugin/xzlook/saved.c, the menu's choices kept in the tail of the XZ-1's settings block, in the GDB simulator with the camera's
own code that loads and saves the block (tests/sim/xzsaved/), and what that rests on in the stock image."""

import shutil
import struct
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain
from test_xz1_image import COPY_END, STOCK, needs_stock

from olyfw import cameras, container, plugin

XZLOOK = ROOT / "plugin" / "xzlook"
ARCH = plugin.arch_dir("xz1")
BASE = cameras.load("xz1").base
CAMERA = {"init": 0x6EC9EBE2, "run": 0x6EC9F58C}
BLOCK, SIZE, USED, DEFAULTS = 0x6068BAE0, 0x10000, 0xCA82, 0x6ECD9460


def main_code() -> bytes:
    return container.unpack(STOCK.read_bytes()).blocks[0].body[: COPY_END - BASE]


@needs_toolchain
@needs_stock
def test_a_choice_survives_power_off(tmp_path):
    source = tmp_path / "xzsaved"
    source.mkdir()
    for name in ("saved.c", "saved.h"):
        shutil.copy(XZLOOK / name, source)
    shutil.copy(SIM / "xzsaved" / "harness.c", source)
    main = tmp_path / "main.bin"
    main.write_bytes(main_code())
    (source / "entry.S").write_text((SIM / "xzsaved" / "entry.S").read_text().replace("main.bin\"", f"{main}\""))
    (source / "plugin.toml").write_text("hooks = []\n")
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(ARCH), arch=ARCH, extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        f"-Wl,--section-start=.fw.main=0x{BASE:x}", *(f"-Wl,--defsym=camera_{n}=0x{a:x}" for n, a in CAMERA.items())))
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-region", "0x6ec00000,0xb00000", "--memory-region", "0x60600000,0x800000",
                          "--memory-region", "0xaff00000,0x100000", "--memory-region", "0x99000000,0x1000000", str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/xzsaved/harness.c)\n{run.stdout}{run.stderr}"


@needs_stock
def test_the_cameras_values_end_before_the_tail_and_nothing_names_it():
    code = main_code()
    at, end = DEFAULTS + 8 - BASE, 8
    while (tag := struct.unpack_from("<H", code, at)[0]):  # {u16 tag, u16 count, values}, put one after another in RAM
        count = struct.unpack_from("<H", code, at + 2)[0]
        size = tag & 3 or 4
        end = (end + size - 1) // size * size + size * count
        at = (at + 4 + size * count + 3) & ~3
    assert end == USED
    whole = container.unpack(STOCK.read_bytes()).blocks[0].body
    prefix = {struct.pack("<I", a << 8)[1:] for a in range((BLOCK + USED) >> 8, (BLOCK + SIZE) >> 8)}
    found = [struct.unpack_from("<I", whole, i - 1)[0] for p in prefix for i in _all(whole, p) if i]
    assert [hex(a) for a in found if BLOCK + USED <= a < BLOCK + SIZE] == []


def _all(data: bytes, what: bytes):
    i = data.find(what)
    while i >= 0:
        yield i
        i = data.find(what, i + 1)
