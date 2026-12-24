"""Taking Panasonic's exposure shift out of the film modes that hold a look (patch.exposure), against Panasonic's code in the
simulator. The shifts themselves were seen on a camera (GF1 test 10); the change was not on one yet."""

import subprocess

import pytest
from conftest import SIM, TOOLCHAIN, needs_toolchain, run_tool
from test_gf1 import camera_accepts_checksums, changed_frames, needs_stock, stock

from lumixfw import patch as gf1

RUN = 0x7BC00000 - 0x510000  # run address of image offset 0, for the block copied to RAM at boot
COPY = 0x200000
PIECE = 0x566D5D, 0x566DFF


@needs_stock
def test_only_the_three_branches_are_let_in():
    image = gf1.deframe(stock())
    for mode, at in gf1.EXPOSURE_AT.items():
        assert image[at - 2:at + 2] == bytes([0xA0, gf1.FILM_MODES.index(mode), 0xC8, 0x0C])  # cmp mode,d0; beq
        for wrong in (at, b"\xcb"), (at, b"\xca\x0c"), (at - 2, b"\xcb\xcb"), (at + 1, b"\xcb\xcb"), (at, b"\xcb" * 3):
            with pytest.raises(gf1.Gf1Error):
                gf1.patch(stock(), [wrong], None)
    edits = gf1.exposure(gf1.FILM_MODES)
    assert len(edits) == 3 and not gf1.exposure(["standard", "dynamic", "nostalgic", "dynamic-bw"])
    raw = gf1.patch(stock(), edits, None)
    assert camera_accepts_checksums(raw)
    assert changed_frames(raw) == sorted({at // 32 for at, _ in edits}) + [len(stock()) // 34 - 1]
    assert any("vibrant, smooth, smooth-bw" in w for w in gf1.warnings(edits))


def _simulate(tmp_path, modes, expected=None) -> int:
    tool, src, image = TOOLCHAIN.tool, SIM / "gf1exposure", gf1.deframe(stock())
    changed = bytearray(image)
    for at, new in gf1.exposure(modes):
        changed[at:at + len(new)] = new
    (tmp_path / "stock.bin").write_bytes(image[slice(*PIECE)])
    (tmp_path / "patched.bin").write_bytes(changed[slice(*PIECE)])
    mask = sum(1 << gf1.FILM_MODES.index(m) for m in (modes if expected is None else expected))
    entry, check, elf = (tmp_path / n for n in ("h.o", "c.o", "sim.elf"))
    run_tool([tool("as"), "-I", str(tmp_path), "-o", str(entry), str(src / "harness.S")])
    run_tool([tool("gcc"), "-O1", "-ffreestanding", f"-DMODES={mask}", "-c", str(src / "check.c"), "-o", str(check)])
    run_tool([tool("ld"), "-Ttext=0x74600000", "-Tdata=0x74640000", "-Tbss=0x74650000", f"--section-start=.fwnew={PIECE[0] + RUN:#x}",
              f"--section-start=.fwold={PIECE[0] + RUN + COPY:#x}", "--no-warn-rwx-segments", "-o", str(elf), str(entry), str(check)])
    try:
        return subprocess.run([tool("run"), "--memory-region", "0x74200000,0x600000", "--memory-region", "0x7bc00000,0x300000",
                               str(elf)], check=False, capture_output=True, timeout=60).returncode
    finally:
        for f in tmp_path.iterdir():  # Panasonic's code: leave none behind
            f.unlink()


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("modes", [(), ("vibrant",), ("smooth",), ("smooth-bw",), ("vibrant", "smooth-bw"), gf1.FILM_MODES])
def test_against_panasonics_code(tmp_path, modes):
    assert _simulate(tmp_path, modes) == 0


@needs_stock
@needs_toolchain
def test_the_comparison_sees_a_fault(tmp_path):
    assert _simulate(tmp_path, ("vibrant",), ("smooth",)) == 3
