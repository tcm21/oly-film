"""plugin/xzlook (the XZ-1's first film looks) in the GDB simulator (tests/sim/xzlook/), linked for the XZ-1 as olyfw
links it."""

import re
import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from looklab.camera import compose
from looklab.looks import load
from olyfw import fwapi, plugin

XZLOOK = ROOT / "plugin" / "xzlook"
FILMLOOK = ROOT / "plugin" / "filmlook"
HEADER = FILMLOOK / "film_looks.h"
ARCH = plugin.arch_dir("xz1")
MOCKED = ("img_curve_build", "img_curve_build89", "img_curve_upload", "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")
# the stock matrices of camera test 4
MATRICES = ((265, -152, 15, -36, 204, -40, 3, -82, 207), (253, -116, -9, -46, 196, -22, -2, -122, 252))


@needs_toolchain
def test_the_picture_mode_picks_the_look(tmp_path):
    source = tmp_path / "plugin" / "xzlook"
    shutil.copytree(XZLOOK, source)
    (tmp_path / "plugin" / "filmlook").mkdir()
    for name in ("film_looks.h", "grain_curves.h", "tonecurve.c", "tonecurve.h", "toning.c", "toning.h"):
        shutil.copy(FILMLOOK / name, tmp_path / "plugin" / "filmlook")
    for name in ("harness.c", "upload.S"):
        shutil.copy(SIM / "xzlook" / name, source)
    shutil.copy(SIM / "colourprobe" / "entry.S", source)
    where = {f.name: f.address for f in fwapi.load(ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(ARCH), arch=ARCH, extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place", "-Wl,--wrap=oly_log_rec",
        *(f"-Wl,--section-start=.fw.{n}=0x{where[n]:x}" for n in MOCKED)))
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-region", "0x6ec00000,0xb00000",
                          "--memory-region", "0x99200000,0x100",
                          "--memory-region", "0x60621000,0x1000",
                          "--memory-region", "0x60640000,0x60000",
                          "--memory-region", "0x60871000,0x1000",
                          "--memory-region", "0x9b610000,0x3000", str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/xzlook/harness.c)\n{run.stdout}{run.stderr}"
    # every look on the camera's two matrices, as the editor's model has it
    got = [[int(v) for v in line.split()] for line in run.stdout.splitlines()]
    assert got == [compose(look.matrix, m) for m in MATRICES for look in load()]


@needs_toolchain
def test_the_plugin_builds(tmp_path, capsys):
    """Without a note on its instructions, alignment or what it does with interrupts off."""
    assert plugin.build(XZLOOK, tmp_path, TOOLCHAIN, ARCH).stat().st_size < plugin.target(ARCH).max_size
    assert "note:" not in capsys.readouterr().out


def test_the_default_looks_are_the_ones_named():
    ids = re.findall(r'^\t"(\w+)",$', HEADER.read_text().split("main_film_ids", 1)[1].split("};")[0], re.M)
    main = (XZLOOK / "main.c").read_text()
    picks = {m[1]: (int(m[2]), m[3]) for m in
             re.finditer(r'OLY_CFG_ENUM\(\w+, "xzlook\.(\w+)", (\d+), main_film_ids\);\s*/\* (\w+) \*/', main)}
    assert set(picks) == {"vivid", "flat", "portrait"}
    assert all(ids[n] == name for n, name in picks.values())
    assert picks["portrait"][1] == "ReggiePortra"
