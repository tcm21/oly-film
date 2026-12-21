"""plugin/nrskip (card diagnostic): the hook on the noise filter's block builder, in the GDB
simulator (tests/sim/nrskip/harness.S), linked as olyfw links a plugin."""

import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

NRSKIP = ROOT / "plugin" / "nrskip"

pytestmark = needs_toolchain


def test_the_hook_hides_the_noise_filter_for_the_jpeg_passes_only(tmp_path):
    source = tmp_path / "source"
    shutil.copytree(NRSKIP, source)
    shutil.copy(SIM / "nrskip" / "harness.S", source)
    address = {f.name: f.address for f in fwapi.load(plugin.ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        f"-Wl,--section-start=.fw.nr_build=0x{address['nr_build']:x}"))
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-region", "0x6f180000,0x580000",
                          "--memory-region", "0x99200000,0x100", str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/nrskip/harness.S)\n{run.stdout}{run.stderr}"


def test_the_plugin_builds(tmp_path):
    assert plugin.build(NRSKIP, tmp_path, TOOLCHAIN).stat().st_size < plugin.target().max_size
