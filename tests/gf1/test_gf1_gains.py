"""The GF1's one change of code: a red and a blue gain for each film mode (lumixfw/gains.S, patch.gains). In the simulator it
is compared with Panasonic's code. It works on a camera too (GF1 test 7)."""

import struct
import subprocess

import pytest
from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain, run_tool
from test_gf1 import camera_accepts_checksums, changed_frames, needs_stock, stock

from lumixfw import patch as gf1

RUN = 0x7BC00000 - 0x510000  # run address of image offset 0, for the block copied to RAM at boot
AT = gf1.GAINS_AT + RUN
COPY = 0x200000  # Panasonic's version sits this much higher in the simulator
PIECE = 0x589C00, 0x58A100  # the function and what it calls
TWO = {"nature": (20, -40), "nostalgic": (-220, 170), "vibrant": (490, -500)}


@needs_toolchain
def test_the_bytes_are_the_assembled_source(tmp_path):
    obj, elf, raw = (tmp_path / n for n in ("g.o", "g.elf", "g.bin"))
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(ROOT / "lumixfw" / "gains.S")])
    run_tool([TOOLCHAIN.tool("ld"), f"--section-start=.new={AT:#x}", "--defsym", "out=0x7bc7a03d", "--defsym", "bracket=0x7bc79f2f",
              "--defsym", "steps=0x7bc7a056", "-e", f"{AT:#x}", "-o", str(elf), str(obj)])
    run_tool([TOOLCHAIN.tool("objcopy"), "-O", "binary", "-j", ".new", str(elf), str(raw)])
    assert raw.read_bytes() == gf1.GAINS_CODE


def test_it_fits_and_points_at_its_own_table():
    at, new = gf1.gains(TWO)
    assert at == gf1.GAINS_AT and len(new) == gf1.GAINS_ROOM
    assert struct.pack("<I", AT + len(gf1.GAINS_CODE)) in gf1.GAINS_CODE
    assert new[len(gf1.GAINS_CODE):].rstrip(b"\xcb") == bytes(
        [128, 128, 128, 128, 131, 123, 128, 128, 100, 150, 191, 64, 128, 128, 128, 128, 128, 128])


@needs_stock
def test_only_this_code_is_let_in():
    at, new = gf1.gains(TWO)
    raw = gf1.patch(stock(), [(at, new)], None)
    assert camera_accepts_checksums(raw)
    last = len(stock()) // 34 - 1
    assert changed_frames(raw) == [*range(at // 32, (at + len(new) - 1) // 32 + 1), last]
    n = len(gf1.GAINS_CODE)
    for wrong in ((at + 1, new), (at, new[:-1]), (at, new + b"\xcb"), (at, b"\x00" + new[1:]), (at, new[:-1] + b"\x00"),
                  (at, new[:n] + b"\x00" + new[n + 1:]), (at, new[:n]), (at, b"")):
        with pytest.raises(gf1.Gf1Error):
            gf1.patch(stock(), [wrong], None)
    assert any("changes code" in w for w in gf1.warnings([(at, new)]))


@pytest.mark.parametrize("bad", [{"sepia": (0, 0)}, {"nature": (600, 0)}, {"nature": (0, -600)}])
def test_bad_gains_are_refused(bad):
    with pytest.raises(gf1.Gf1Error):
        gf1.gains(bad)


def _simulate(tmp_path, new: bytes) -> subprocess.CompletedProcess:
    image, src, tool = gf1.deframe(stock()), SIM / "gf1gains", TOOLCHAIN.tool
    lo, hi = PIECE
    old = image[lo:hi]
    (tmp_path / "stock.bin").write_bytes(old)
    (tmp_path / "patched.bin").write_bytes(old[:gf1.GAINS_AT - lo] + new + old[gf1.GAINS_AT - lo + len(new):])
    (tmp_path / "tabs.bin").write_bytes(image[0x61C200:0x61C800])
    entry, check, elf = (tmp_path / n for n in ("h.o", "c.o", "sim.elf"))
    run_tool([tool("as"), "-I", str(tmp_path), "-o", str(entry), str(src / "harness.S")])
    run_tool([tool("gcc"), "-O1", "-ffreestanding", "-c", str(src / "check.c"), "-o", str(check)])
    libgcc = run_tool([tool("gcc"), "-print-libgcc-file-name"]).strip()
    run_tool([tool("ld"), "--defsym", f"fwnew={0x589F4E + RUN:#x}", "--defsym", f"fwold={0x589F4E + RUN + COPY:#x}",
              "-Ttext=0x74600000", "-Tdata=0x74640000", "-Tbss=0x74650000", f"--section-start=.fwnew={lo + RUN:#x}",
              f"--section-start=.fwold={lo + RUN + COPY:#x}", f"--section-start=.tabs={0x61C200 + RUN:#x}", "--no-warn-rwx-segments",
              "-o", str(elf), str(entry), str(check), libgcc])
    try:
        return subprocess.run([tool("run"), "--memory-region", "0x74200000,0x600000", "--memory-region", "0x7bc00000,0x300000",
                               str(elf)], check=False, capture_output=True, text=True, timeout=120)
    finally:
        for f in tmp_path.iterdir():  # Panasonic's code: leave none behind
            f.unlink()


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("by_mode", [{}, TWO])
def test_against_panasonics_code(tmp_path, by_mode):
    result = _simulate(tmp_path, gf1.gains(by_mode)[1])
    assert result.returncode == 0, f"exit status {result.returncode}\n{result.stderr}"


@needs_stock
@needs_toolchain
def test_the_comparison_sees_a_fault(tmp_path):
    new = gf1.gains(TWO)[1]
    at = new.index(bytes.fromhex("f8c407"))  # lsr 7,d0
    assert _simulate(tmp_path, new[:at + 2] + b"\x06" + new[at + 3:]).returncode in range(2, 9)
