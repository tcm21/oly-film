"""The grain diagnostic (plugin/grain/): its hand-written loop must give the same words as a plain C
version, in the GDB simulator (tests/sim/grain/check.c), and the plugin must build."""

import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain, run_tool

from olyfw import plugin

GRAIN = ROOT / "plugin" / "grain"

pytestmark = needs_toolchain


def test_kernel_matches_the_c_reference(tmp_path):
    elf = tmp_path / "check.elf"
    run_tool([TOOLCHAIN.tool("gcc"), *plugin.target().cflags, "-nostdlib", f"-I{GRAIN}",
              "-Wl,-Ttext=0x6f000000", "-Wl,--no-warn-rwx-segments", "-o", str(elf),
              str(SIM / "grain" / "check.c"), str(GRAIN / "core.c"), str(GRAIN / "kern.S"), "-lgcc"])
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-region", "0x6f000000,0x800000", str(elf)],
                         check=False, capture_output=True, text=True)
    assert run.returncode == 0, f"check {run.returncode} (sim/grain/check.c)\n{run.stdout}{run.stderr}"


def test_the_plugin_builds(tmp_path):
    assert plugin.build(GRAIN, tmp_path, TOOLCHAIN).stat().st_size < plugin.target().max_size
