"""plugin/memcheck (card diagnostic, the XZ-1's camera test 3) in the GDB simulator (tests/sim/memcheck/), linked for the
XZ-1 as olyfw links it: what it reports, and when it writes the card."""

import re
import shutil
import subprocess

import pytest
from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

MEMCHECK = ROOT / "plugin" / "memcheck"
ARCH = plugin.arch_dir("xz1")
MOCKED = ("OlyTaskSleep", "fat_save_file", "dcache_purge_all", "irq_mask", "irq_mask_restore", "key_state")
HI = 0x6F500000  # the middle of the loader task's stack

pytestmark = needs_toolchain


def run(tmp_path, checks, address="0", at=8, ms=1000, mounted=1, fails=0):
    """The card writes: (check, file name, text)."""
    source = tmp_path / "source"
    shutil.copytree(MEMCHECK, source)
    for name in ("harness.c", "entry.S"):
        shutil.copy(SIM / "memcheck" / name, source)
    (source / "scenario.h").write_text(
        f"#define SC_CHECKS {checks}u\n#define SC_AT {at}u\n#define SC_ADDRESS ({address})\n"
        f"#define SC_MS {ms}u\n#define SC_MOUNTED {mounted}\n#define SC_FAILS {fails}u\n")
    where = {f.name: f.address for f in fwapi.load(ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(ARCH), arch=ARCH, extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        *(f"-Wl,--section-start=.fw.{n}=0x{where[n]:x}" for n in MOCKED)))
    # code and plugin memory under both addresses, as on the camera
    done = subprocess.run([TOOLCHAIN.tool("run"), "--memory-alias", "0x6ec00000,0x910000,0xaec00000",
                           "--memory-region", "0x608ab000,0x1000", "--memory-region", "0x99200000,0x100",
                           "--memory-region", "0x60600000,0x100000", str(elf)],
                          check=False, capture_output=True, text=True, timeout=120)
    assert done.returncode == 0, f"check {done.returncode} (sim/memcheck/harness.c)\n{done.stdout}{done.stderr}"
    parts = re.split(r"^@(\d+) (.{11})\n", done.stdout.replace("\r", ""), flags=re.M)[1:]
    return [(int(parts[i]), parts[i + 1], parts[i + 2]) for i in range(0, len(parts), 3)]


def value(text, name):
    return int(re.search(rf"{name} (\d+)", text)[1])


def test_five_minutes_with_nothing_changed(tmp_path):
    """The start report before any picture, then silence for 5 1/2 minutes, then one a minute."""
    writes = run(tmp_path, checks=300, ms=1376)
    assert [(n, name) for n, name, _ in writes] == [(5, "MEMSTARTLOG"), (240, "MEMCHECKLOG"), (284, "MEMCHECKLOG")]
    first, passed = writes[0][2], writes[1][2]
    assert "nothing changed, too few checks yet" in first
    assert passed.startswith("memcheck: PASSED, nothing changed\nchecks 240 in 330 s, needed 240\n")
    assert passed.endswith("\nEND\n") and "first seen" not in passed
    assert value(passed, "changed words now") == 0 and value(passed, "last status") == 0
    lo, hi = (int(v, 16) for v in re.search(r"watched (\w+) to (\w+)", passed).groups())
    assert hi == HI and lo % 64 == 0
    assert 0 < value(passed, "stack used at most") < 0x1000


@pytest.mark.parametrize("address", ["((uint32_t)oly_bss_end + 63u) & ~63u", hex(HI - 4), "0x6F4E0000"])
def test_a_changed_word_is_written_at_once(tmp_path, address):
    writes = run(tmp_path, checks=12, address=address)
    assert [(n, name) for n, name, _ in writes] == [(5, "MEMSTARTLOG"), (8, "MEMCHECKLOG")]
    text = writes[1][2]
    assert text.startswith("memcheck: CHANGED, NOT PASSED\n") and "first seen at check 8\n" in text
    seen = re.search(r"last seen from (\w+) to (\w+)\n  (\w+) held DEADBEEF\nEND", text)
    assert seen and len(set(seen.groups())) == 1
    if address.startswith("0x"):
        assert int(seen[1], 16) == int(address, 16)


def test_our_own_code_is_checked_too(tmp_path):
    writes = run(tmp_path, checks=12, address="OLY_LOAD_BASE + 0x3FC", at=8)
    assert "CHANGED, NOT PASSED" in writes[1][2] and value(writes[1][2], "changed in checks:") == 1


def test_a_deep_stack_is_no_failure(tmp_path):
    writes = run(tmp_path, checks=12, address=hex(HI + 0x100), at=3)
    assert [n for n, _, _ in writes] == [5]
    assert value(writes[0][2], "stack used at most") == 0x1F00 and "nothing changed" in writes[0][2]


def test_no_card_no_write(tmp_path):
    assert run(tmp_path, checks=12, address="0x6F4E0000", mounted=0) == []


def test_a_failed_write_is_tried_again(tmp_path):
    writes = run(tmp_path, checks=12, fails=2)
    assert [(n, name) for n, name, _ in writes] == [(n, "MEMSTARTLOG") for n in (5, 6, 7)]
    assert "last status 00000E0C" in writes[2][2]


def test_failing_writes_do_not_go_on_into_the_pictures(tmp_path):
    """A full card: only in the first 15 s, and one try for a changed word."""
    writes = run(tmp_path, checks=60, fails=999, address="0x6F4E0000", at=40)
    assert [(n, name) for n, name, _ in writes] == [(n, "MEMSTARTLOG") for n in range(5, 16)] + [(40, "MEMCHECKLOG")]


def test_the_plugin_builds(tmp_path, capsys):
    """Without a note on its instructions, alignment or interrupts, and small: what it occupies is not watched."""
    assert plugin.build(MEMCHECK, tmp_path, TOOLCHAIN, ARCH).stat().st_size < 0x1000
    assert "note:" not in capsys.readouterr().out
    # the code sum covers the whole image: a variable in it would look like a change (padding is fine)
    sections = subprocess.run([TOOLCHAIN.tool("objdump"), "-h", str(tmp_path / "plugin.elf")],
                              check=True, capture_output=True, text=True).stdout
    assert re.search(r" \.text +[0-9a-f]{8}", sections)
    assert all(int(size, 16) < 4 for size in re.findall(r" \.(?:data|oly_cfg) +([0-9a-f]{8})", sections))
