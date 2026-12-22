"""plugin/colourprobe (card diagnostic, the XZ-1's camera test 4) in the GDB simulator (tests/sim/colourprobe/), linked
for the XZ-1 as olyfw links it, and decode.py on the lines it writes."""

import importlib.util
import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

COLOURPROBE = ROOT / "plugin" / "colourprobe"
ARCH = plugin.arch_dir("xz1")
MOCKED = ("img_curve_build", "img_curve_build89", "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")

spec = importlib.util.spec_from_file_location("colourprobe_decode", COLOURPROBE / "decode.py")
decode = importlib.util.module_from_spec(spec)
spec.loader.exec_module(decode)


@needs_toolchain
def test_the_hooks_read_and_change_nothing(tmp_path):
    source = tmp_path / "source"
    shutil.copytree(COLOURPROBE, source)
    for name in ("harness.c", "entry.S"):
        shutil.copy(SIM / "colourprobe" / name, source)
    where = {f.name: f.address for f in fwapi.load(ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(ARCH), arch=ARCH, extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        "-Wl,--wrap=oly_log_rec",
        *(f"-Wl,--section-start=.fw.{n}=0x{where[n]:x}" for n in MOCKED)))
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-region", "0x6ec00000,0xb00000",
                          "--memory-region", "0x99200000,0x100", str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/colourprobe/harness.c)\n{run.stdout}{run.stderr}"

    # what the plugin logged, through decode.py: event 1 is the harness's mode 4 still
    events, curves = decode.read(run.stdout)
    assert [e["n"] for e in events] == list(range(128)) and all("gamma" in e for e in events)
    e = events[1]
    assert (e["second"], e["mode"], e["live"], e["iso"]) == (7, 4, 0, 1234)
    names = ("sharpness", "contrast", "gradation", "ucExpose", "saturation", "ucType", "noise filter")
    assert [e[n] for n in names] == list(range(0x10, 0x17))
    assert (e["picture mode"], e["ucFunc"], e["ucTcp"]) == (0x21, 0x22, 0x23)
    assert e["matrix"] == [0xC3, -2, -3, -4, 0xC3, -6, -7, -8, 0xC3] and e["base"] == list(range(100, 109))
    assert e["black"] == [0x100, 0x110, 0x100, 0x180] and (e["coring"], e["strength"]) == (3, 0x120)
    assert (e["flags"], e["param flags"]) == (0x00800000, 0x82)
    kept = {total: entries for sums in curves.values() for total, entries in sums.items()}
    assert len(kept) == 8 and kept[e["tone"][1]] == [4 * i for i in range(256)]
    assert kept[e["gamma"][1]] == [1023 - i for i in range(256)]
    assert events[3]["live"] == 1 and "passes: still" in run.stdout
    # a full log fits in the file (64 KiB, 15 bytes a line for the time and the line end)
    assert len(run.stdout) + 15 * run.stdout.count("\n") < 0xF000


@needs_toolchain
def test_the_plugin_builds(tmp_path, capsys):
    """Without a note on its instructions, alignment or what it does with interrupts off."""
    assert plugin.build(COLOURPROBE, tmp_path, TOOLCHAIN, ARCH).stat().st_size < plugin.target(ARCH).max_size
    assert "note:" not in capsys.readouterr().out


LOG = """\
[    0.000] ===== olyfw log boot: build 12345678, boot cause 01
[   70.000] curve 0 at 608741d0 sum 0000abcd
[   70.000] v 00000001 00020003 00040005 00060007
[   70.000] #0 t12 m1 l0
[   70.000] s 000000c8 01ff0010 00020300 03000005
[   70.000] w 01000100 01800110 0003 0120
[   70.000] m 00c3ffd8 fff5ffd0 00d9ffd7 fffeffc0
[   70.000] b 00a00000 00000080 00000000 00000080
[   70.000] n 00c2 0080 00800000 00000082
[   70.000] c 6ee81234 00001111 608741d0 0000abcd
[   71.000] passes: still 1, live 0, slowest 90 us
"""


def test_decode():
    events, curves = decode.read(LOG)
    assert curves == {0x608741D0: {0xABCD: [0, 1, 2, 3, 4, 5, 6, 7]}}
    (e,) = events
    assert (e["n"], e["second"], e["mode"], e["live"], e["iso"]) == (0, 12, 1, 0, 200)
    assert (e["sharpness"], e["contrast"], e["gradation"], e["ucExpose"]) == (1, -1, 0, 0x10)
    assert (e["saturation"], e["ucType"], e["noise filter"]) == (0, 2, 3)
    assert (e["picture mode"], e["ucFunc"], e["ucTcp"]) == (3, 0, 0)
    assert e["black"] == [0x100, 0x100, 0x110, 0x180] and e["coring"] == 3 and e["strength"] == 0x120
    assert e["matrix"] == [0xC3, -40, -11, -48, 0xD9, -41, -2, -64, 0xC2]
    assert e["base"][0] == 160 and e["base"][8] == 128 and e["param flags"] == 0x82
    assert e["tone"] == (0x6EE81234, 0x1111) and e["gamma"] == (0x608741D0, 0xABCD)
    assert "ISO 200" in decode.table(events, curves)
