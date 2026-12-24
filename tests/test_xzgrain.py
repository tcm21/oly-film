"""plugin/xzlook/grain.c, the camera's grain texture on the XZ-1's stills, by way of plugin/xzgrain (card diagnostic): its hook on the image pass, in the GDB
simulator (tests/sim/xzgrain/), with stand-ins for the camera's JPEG heap, flash read, mix and convert pass. The entry points
are the E-P2 test's: register lists and frames are the same on both cameras."""

import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

XZGRAIN = ROOT / "plugin" / "xzgrain"
XZLOOK = ROOT / "plugin" / "xzlook"
ARCH = plugin.arch_dir("xz1")
MOCKED = ("img_exec", "img_pass", "dcache_purge_all", "img_block_convert", "sem_wait", "sem_signal", "jpeg_heap_find",
          "jpeg_heap_free", "flash_read", "img_mix", "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")


def test_the_entry_points_are_the_ep2s():
    ours, ep2 = ({f.name: (f.saves, f.frame) for f in fwapi.load(a / "firmware.toml").functions}
                 for a in (ARCH, plugin.ARCH))
    assert {n: ours[n] for n in MOCKED} == {n: ep2[n] for n in MOCKED}


@needs_toolchain
def test_each_strength_gets_its_grain(tmp_path):
    source = tmp_path / "xzgrain"
    source.mkdir()
    for name in ("grain.c", "plugin.toml"):
        shutil.copy(XZGRAIN / name, source)
    (tmp_path / "filmlook").mkdir()
    (tmp_path / "xzlook").mkdir()
    for name in ("grain.c", "grain.h"):
        shutil.copy(XZLOOK / name, tmp_path / "xzlook")
    shutil.copy(ROOT / "plugin" / "filmlook" / "grain_curves.h", tmp_path / "filmlook")
    shutil.copy(SIM / "xzgrain" / "harness.c", source)
    shutil.copy(SIM / "filmgrain" / "entry.S", source)
    address = {f.name: f.address for f in fwapi.load(ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(ARCH), arch=ARCH, extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        *(f"-Wl,--section-start=.fw.{n}=0x{address[n]:x}" for n in MOCKED)))
    # the raw frames and the JPEG heap twice: uncached and cached
    regions = ("0x6ec00000,0xb00000", "0x60760000,0x10000", "0x60870000,0x10000", "0x99200000,0x100",
               "0xa1100000,0xb000000", "0x61100000,0xb000000")
    run = subprocess.run([TOOLCHAIN.tool("run"), *(a for r in regions for a in ("--memory-region", r)), str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/xzgrain/harness.c)\n{run.stdout}{run.stderr}"


@needs_toolchain
def test_the_plugin_builds(tmp_path, capsys):
    """Without a note on its instructions, alignment or what it does with interrupts off."""
    assert plugin.build(XZGRAIN, tmp_path, TOOLCHAIN, ARCH).stat().st_size < plugin.target(ARCH).max_size
    assert "note:" not in capsys.readouterr().out
