"""plugin/poolprobe (card diagnostic for the XZ-1's grain) in the GDB simulator (tests/sim/poolprobe/), linked for the
XZ-1 as olyfw links it, and decode.py on the lines it writes."""

import importlib.util
import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

POOLPROBE = ROOT / "plugin" / "poolprobe"
ARCH = plugin.arch_dir("xz1")
MOCKED = ("img_exec", "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")

spec = importlib.util.spec_from_file_location("poolprobe_decode", POOLPROBE / "decode.py")
decode = importlib.util.module_from_spec(spec)
spec.loader.exec_module(decode)


@needs_toolchain
def test_the_hook_reads_the_marks_and_changes_nothing(tmp_path):
    source = tmp_path / "source"
    shutil.copytree(POOLPROBE, source)
    for name in ("harness.c", "entry.S"):
        shutil.copy(SIM / "poolprobe" / name, source)
    where = {f.name: f.address for f in fwapi.load(ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(ARCH), arch=ARCH, extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        "-Wl,--wrap=oly_log_rec",
        *(f"-Wl,--section-start=.fw.{n}=0x{where[n]:x}" for n in MOCKED)))
    regions = ("0x6ec00000,0xb00000", "0x60870000,0x10000", "0x99200000,0x100")
    run = subprocess.run([TOOLCHAIN.tool("run"), *(a for r in regions for a in ("--memory-region", r)), str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/poolprobe/harness.c)\n{run.stdout}{run.stderr}"

    passes, idle = decode.read(run.stdout)
    assert [p["n"] for p in passes] == list(range(240)) and all("flags" in p for p in passes)
    p = passes[0]
    assert (p["mode"], p["code"], p["gap"], p["us"], p["status"]) == (1, 0x4A, 0, 1000, 0)
    assert (p["heap"], p["frames"], p["frames free"], p["pool free"], p["pool run"]) == (0x11FF, 0x21, 6, 256, 256)
    assert p["in size"] == p["out size"] == (3648, 2736) and p["jpeg"] == 0xA8D28100
    p = passes[1]
    assert (p["mode"], p["weights"], p["status"], p["others"]) == (24, 0x01000080, 0x2D70, [2, 0x16])
    assert (p["pool free"], p["pool run"]) == (176, 121)
    assert len(idle) == 1 and idle[0]["pool free"] == 256 and not idle[0]["heap"]
    # a full log fits in the file (64 KiB, 15 bytes a line for the time and the line end)
    assert len(run.stdout) + 15 * run.stdout.count("\n") < 0xF000


@needs_toolchain
def test_the_plugin_builds(tmp_path, capsys):
    """Without a note on its instructions, alignment or what it does with interrupts off."""
    assert plugin.build(POOLPROBE, tmp_path, TOOLCHAIN, ARCH).stat().st_size < plugin.target(ARCH).max_size
    assert "note:" not in capsys.readouterr().out


def memory(heap=0, frames=0, others=(), free=256, run=256):
    return {"heap": heap, "frames": frames, "others": list(others), "pool free": free, "pool run": run}


def test_room():
    assert decode.POOL_NEED * decode.POOL_BLOCK >= decode.PICTURE + decode.STRIP
    assert decode.HEAP_NEED * decode.HEAP_BLOCK >= decode.PICTURE + decode.STRIP
    assert decode.room(memory()) == ["heap", "pool", "two frames"]
    assert decode.room(memory(heap=0b1111111110)) == ["pool", "two frames"]     # 6 in a row at the top
    assert decode.room(memory(heap=0b0111111111)) == ["heap", "pool", "two frames"]
    assert decode.room(memory(frames=0b00100001)) == ["heap", "two frames"]     # the pool needs frames 5 to 8
    assert decode.room(memory(frames=0b01010101)) == ["heap"]
    assert decode.room(memory(frames=0xF0, free=100, run=100)) == ["heap", "pool"]  # the pool holds them itself
    assert decode.room(memory(others=[8])) == ["heap"]


LOG = """\
[    1.000] poolprobe: loaded at 6f4c0000, 2000 bytes
[   70.000] p 00000100 00000000 0003d090 00000000
[   90.000] poolprobe: loaded at 6f4c0000, 2000 bytes
[  170.000] p 0000014a 00000000 0003d090 00002d70
[  170.000] m 1fff0107 00100100 6f700000 00000000
[  170.000] a a1121d00 00000000 a8d28100 00500000
[  170.000] z 0ab00e40 0ab00e40 00800000
[  170.000] idle 00000008 00100100
"""


def test_the_table():
    passes, idle = decode.read(LOG)
    assert len(passes) == 1 and len(idle) == 1      # the last start only
    text = decode.table(passes, idle)
    assert "took  250.0 ms" in text and "heap XXXXXXXXXXXXX... frames X......." in text
    assert "ROOM: pool, two frames" in text and "status 2d70" in text and "at rest: heap ................" in text
