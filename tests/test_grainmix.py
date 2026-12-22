"""plugin/grainmix (card diagnostic): its hook on the image pass, in the GDB simulator (tests/sim/grainmix/),
with stand-ins for the camera's JPEG heap, flash read, mix and convert pass, linked as olyfw links a plugin."""

import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

GRAINMIX = ROOT / "plugin" / "grainmix"

MOCKED = ("img_exec", "img_pass", "dcache_purge_all", "img_block_convert", "sem_wait", "sem_signal", "jpeg_heap_find", "jpeg_heap_free", "flash_read", "img_mix",
          "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")

pytestmark = needs_toolchain


def test_the_grain_and_the_curve_go_into_two_shots_of_three(tmp_path):
    source = tmp_path / "source"
    shutil.copytree(GRAINMIX, source)
    for name in ("harness.c", "entry.S"):
        shutil.copy(SIM / "grainmix" / name, source)
    address = {f.name: f.address for f in fwapi.load(plugin.ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        *(f"-Wl,--section-start=.fw.{n}=0x{address[n]:x}" for n in MOCKED)))
    regions = ("0x6f180000,0x580000", "0x603f0000,0x10000", "0x60470000,0x10000", "0x99200000,0x100",
               "0xaa530000,0x2800000",
               "0x6a530000,0x2800000")
    run = subprocess.run([TOOLCHAIN.tool("run"), *(a for r in regions for a in ("--memory-region", r)),
                          str(elf)], check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/grainmix/harness.c)\n{run.stdout}{run.stderr}"


def test_the_plugin_builds(tmp_path):
    assert plugin.build(GRAINMIX, tmp_path, TOOLCHAIN).stat().st_size < plugin.target().max_size
