"""plugin/grainyprobe (card diagnostic): the hook on the image pass, in the GDB simulator
(tests/sim/grainyprobe/), linked as olyfw links a plugin."""

import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

GRAINYPROBE = ROOT / "plugin" / "grainyprobe"

MOCKED = ("img_exec", "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")

pytestmark = needs_toolchain


def test_the_hook_lists_the_shot_and_reads_the_mix(tmp_path):
    source = tmp_path / "source"
    shutil.copytree(GRAINYPROBE, source)
    for name in ("harness.c", "entry.S"):
        shutil.copy(SIM / "grainyprobe" / name, source)
    address = {f.name: f.address for f in fwapi.load(plugin.ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        *(f"-Wl,--section-start=.fw.{n}=0x{address[n]:x}" for n in MOCKED)))
    regions = ("0x6f180000,0x580000", "0xa1000000,0x9000000", "0x99200000,0x100")
    run = subprocess.run([TOOLCHAIN.tool("run"), *(a for r in regions for a in ("--memory-region", r)),
                          str(elf)], check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/grainyprobe/harness.c)\n{run.stdout}{run.stderr}"


def test_the_plugin_builds(tmp_path):
    assert plugin.build(GRAINYPROBE, tmp_path, TOOLCHAIN).stat().st_size < plugin.target().max_size
