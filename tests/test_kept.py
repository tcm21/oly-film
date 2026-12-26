"""plugin/filmlook/kept.c, each picture mode's look and grain kept in the tail of the E-P2's settings block, in the GDB simulator
with the camera's own code that loads and saves the block (tests/sim/kept/), and what that rests on in the stock image."""

import shutil
import struct
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain, stock_image

from looklab import looks
from olyfw import cameras, container, plugin

FILMLOOK = ROOT / "plugin" / "filmlook"
BASE = cameras.load("ep2").base
END = 0x6F371000  # what the simulator gets of the main code: all of the settings' code and defaults
CAMERA = {"init": 0x6F1C09DE, "run": 0x6F1C1385}
BLOCK, SIZE, USED, AT, DEFAULTS = 0x603D5FF8, 0x10000, 0x6A26, 0xFF00, 0x6F2E1910


def whole_code() -> bytes:
    return container.unpack(stock_image()).blocks[0].body


@needs_toolchain
def test_a_choice_survives_power_off(tmp_path):
    source = tmp_path / "kept"
    source.mkdir()
    for name in ("kept.c", "kept.h"):
        shutil.copy(FILMLOOK / name, source)
    shutil.copy(SIM / "kept" / "harness.c", source)
    main = tmp_path / "main.bin"
    main.write_bytes(whole_code()[: END - BASE])
    (source / "entry.S").write_text((SIM / "kept" / "entry.S").read_text().replace("main.bin\"", f"{main}\""))
    (source / "plugin.toml").write_text("hooks = []\n")
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        f"-Wl,--section-start=.fw.main=0x{BASE:x}", *(f"-Wl,--defsym=camera_{n}=0x{a:x}" for n, a in CAMERA.items())))
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-region", "0x6f180000,0x600000", "--memory-region", "0x60200000,0x300000",
                          "--memory-region", "0xaff00000,0x100000", "--memory-region", "0x99200000,0x1000", str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/kept/harness.c)\n{run.stdout}{run.stderr}"


def test_the_cameras_values_end_before_the_tail_and_nothing_names_our_place():
    code = whole_code()
    at, end = DEFAULTS + 8 - BASE, 8
    while (tag := struct.unpack_from("<H", code, at)[0]):  # {u16 tag, u16 count, values}, put one after another in RAM
        count = struct.unpack_from("<H", code, at + 2)[0]
        size = tag & 3 or 4
        end = (end + size - 1) // size * size + size * count
        at = (at + 4 + size * count + 3) & ~3
    assert end == USED
    # words in the image whose value lies in the last page before and behind the record, cached or not
    named = [i for alias in (0x6, 0xA) for a in range(BLOCK + AT - 0x100, BLOCK + SIZE)
             for i in [code.find(struct.pack("<I", alias << 28 | a & 0x0FFFFFFF))] if i >= 0]
    assert named == []


def test_no_two_looks_have_the_same_number():
    def number(text: str) -> int:  # kept_id
        h = 0x811C9DC5
        for c in text.encode("ascii"):
            h = (h ^ c) * 0x01000193 & 0xFFFFFFFF
        return (h ^ h >> 24) & 0xFFFFFF

    ids = [x.id for x in looks.load()]
    assert len({number(i) for i in ids} | {0}) == len(ids) + 1
