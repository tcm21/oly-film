"""The GF1's red and blue black level for each film mode, in photos (lumixfw/levels.S, patch.levels). In the simulator it is
compared with Panasonic's code. It has not run on a camera."""

import struct
import subprocess

import pytest
from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain, run_tool
from test_gf1 import camera_accepts_checksums, changed_frames, needs_stock, stock

from lumixfw import patch as gf1

RUN = 0x7BC00000 - 0x510000  # run address of image offset 0, for the block copied to RAM at boot
COPY = 0x200000  # Panasonic's version sits this much higher in the simulator
PIECE = 0x5B8900, 0x5C2D00  # the function, the test routine and the two small ones it calls
TABLE = gf1.LEVELS_AT + RUN + len(gf1.LEVELS_CODE)
TWO = {"nature": (138, 173), "nostalgic": (-256, 256), "smooth-bw": (1, -1), "standard": (-3, 7)}


@needs_toolchain
def test_the_bytes_are_the_assembled_source(tmp_path):
    obj, elf = tmp_path / "l.o", tmp_path / "l.elf"
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(ROOT / "lumixfw" / "levels.S")])
    run_tool([TOOLCHAIN.tool("ld"), f"--section-start=.hook={gf1.LEVELS_HOOK_AT + RUN:#x}",
              f"--section-start=.new={gf1.LEVELS_AT + RUN:#x}", "--defsym", "back=0x7bca893a", "--defsym", "skip=0x7bca95b6",
              "-e", f"{gf1.LEVELS_AT + RUN:#x}", "-o", str(elf), str(obj)])
    for section, want in ("hook", gf1.LEVELS_HOOK.rstrip(gf1.NOP)), ("new", gf1.LEVELS_CODE):
        raw = tmp_path / section
        run_tool([TOOLCHAIN.tool("objcopy"), "-O", "binary", "-j", f".{section}", str(elf), str(raw)])
        assert raw.read_bytes() == want


def test_it_fits_and_the_table_is_where_the_code_looks():
    (hook_at, hook), (at, new) = gf1.levels(TWO)
    assert len(hook) == 0x7BCA893A - 0x7BCA892E and hook_at + RUN == 0x7BCA892E
    assert at + RUN == 0x7BCA94DD and at + len(new) + RUN == 0x7BCA95B6
    assert TABLE % 2 == 0  # 16-bit reads
    assert struct.pack("<I", TABLE) in gf1.LEVELS_CODE
    assert struct.unpack_from("<18h", new, len(gf1.LEVELS_CODE)) == (-3, 7, 0, 0, 138, 173, 0, 0, -256, 256, 0, 0, 0, 0, 0, 0, 1, -1)


@needs_stock
def test_what_it_replaces():
    """The four stores of one level, and code that only runs with two test settings that are 0."""
    image = gf1.deframe(stock())
    assert image[gf1.LEVELS_HOOK_AT:][:len(gf1.LEVELS_HOOK)] == bytes.fromhex("f89304f89306f89308f8930a")
    assert image[gf1.LEVELS_AT:][:6] == bytes.fromhex("fcafbaa80074")  # reads the test setting beside them
    assert image[0x7FAC02:0x7FAC06] == bytes(4)


@needs_stock
def test_only_this_code_is_let_in():
    hook, code = gf1.levels(TWO)
    raw = gf1.patch(stock(), [hook, code], None)
    assert camera_accepts_checksums(raw)
    want = {f for at, new in (hook, code) for f in range(at // 32, (at + len(new) - 1) // 32 + 1)}
    assert set(changed_frames(raw)) == want | {len(stock()) // 34 - 1}
    assert gf1.patch(stock(), [code, hook], None) == raw
    at, new = code
    n = len(gf1.LEVELS_CODE)
    for wrong in ([hook], [code], [hook, (at, b"\x00" + new[1:])], [hook, (at, new[:-1])], [hook, (at, new[:-1] + b"\x00")],
                  [hook, (at, new[:n] + struct.pack("<h", 257) + new[n + 2:])], [(hook[0], hook[1][:-1] + b"\x00"), code],
                  [(hook[0] + 1, hook[1]), code], [hook, code, hook]):
        with pytest.raises(gf1.Gf1Error):
            gf1.patch(stock(), wrong, None)
    assert any("black level" in w for w in gf1.warnings([hook, code]))


@pytest.mark.parametrize("bad", [{"sepia": (0, 0)}, {"nature": (257, 0)}, {"nature": (0, -257)}])
def test_bad_levels_are_refused(bad):
    with pytest.raises(gf1.Gf1Error):
        gf1.levels(bad)


def _simulate(tmp_path, edits) -> subprocess.CompletedProcess:
    image, src, tool = gf1.deframe(stock()), SIM / "gf1levels", TOOLCHAIN.tool
    lo, hi = PIECE
    new = bytearray(image[lo:hi])
    for at, raw in edits:
        new[at - lo:at - lo + len(raw)] = raw
    (tmp_path / "stock.bin").write_bytes(image[lo:hi])
    (tmp_path / "patched.bin").write_bytes(new)
    entry, check, elf = (tmp_path / n for n in ("h.o", "c.o", "sim.elf"))
    run_tool([tool("as"), "-I", str(tmp_path), "-o", str(entry), str(src / "harness.S")])
    run_tool([tool("gcc"), "-O1", "-ffreestanding", f"-DTABLE={TABLE:#x}", "-c", str(src / "check.c"), "-o", str(check)])
    libgcc = run_tool([tool("gcc"), "-print-libgcc-file-name"]).strip()
    run_tool([tool("ld"), "--defsym", f"fwnew={0x5B8912 + RUN:#x}", "--defsym", f"fwold={0x5B8912 + RUN + COPY:#x}",
              "-Ttext=0x74600000", "-Tdata=0x74640000", "-Tbss=0x74650000", f"--section-start=.fwnew={lo + RUN:#x}",
              f"--section-start=.fwold={lo + RUN + COPY:#x}", "--no-warn-rwx-segments", "-o", str(elf), str(entry), str(check), libgcc])
    try:
        return subprocess.run([tool("run"), "--memory-region", "0x74200000,0x600000", "--memory-region", "0x7bc00000,0x300000",
                               "--memory-region", "0x9c001000,0x1000", str(elf)], check=False, capture_output=True, text=True, timeout=120)
    finally:
        for f in tmp_path.iterdir():  # Panasonic's code: leave none behind
            f.unlink()


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("by_mode", [{}, TWO])
def test_against_panasonics_code(tmp_path, by_mode):
    result = _simulate(tmp_path, gf1.levels(by_mode))
    assert result.returncode == 0, f"exit status {result.returncode}\n{result.stderr}"


@needs_stock
@needs_toolchain
def test_the_comparison_sees_red_and_blue_swapped(tmp_path):
    hook, (at, new) = gf1.levels(TWO)
    red, blue = new.index(bytes.fromhex("f89708")), new.index(bytes.fromhex("f89706"))
    wrong = bytearray(new)
    wrong[red + 2], wrong[blue + 2] = 6, 8
    assert _simulate(tmp_path, [hook, (at, bytes(wrong))]).returncode in (7, 8)
