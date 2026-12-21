"""plugin/toneprobe (card diagnostic): the hook on the curve upload, in the GDB simulator
(tests/sim/toneprobe/), linked as olyfw links a plugin. The tables are memory here: what the
camera's tables give back on a read is what the probe is for."""

import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

TONEPROBE = ROOT / "plugin" / "toneprobe"

MOCKED = ("img_curve_upload", "fn_release", "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")

pytestmark = needs_toolchain


def test_the_hook_reads_the_tables_and_writes_the_tint(tmp_path):
    source = tmp_path / "source"
    shutil.copytree(TONEPROBE, source)
    for name in ("harness.c", "entry.S"):
        shutil.copy(SIM / "toneprobe" / name, source)
    address = {f.name: f.address for f in fwapi.load(plugin.ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        *(f"-Wl,--section-start=.fw.{n}=0x{address[n]:x}" for n in MOCKED)))
    regions = ("0x6f180000,0x580000", "0x603f0000,0x10000", "0x60380000,0x10000",
               "0x9b610000,0x3000", "0x99200000,0x100")
    run = subprocess.run([TOOLCHAIN.tool("run"), *(a for r in regions for a in ("--memory-region", r)),
                          str(elf)], check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/toneprobe/harness.c)\n{run.stdout}{run.stderr}"


def test_the_plugin_builds(tmp_path):
    assert plugin.build(TONEPROBE, tmp_path, TOOLCHAIN).stat().st_size < plugin.target().max_size
