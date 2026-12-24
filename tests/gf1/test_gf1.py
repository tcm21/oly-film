"""The GF1 update file patcher, checked against the stock file. Static only: nothing here has run on a camera.

The checksums are written out again here, byte by byte as the camera does them, not taken from lumixfw.patch."""

import argparse
import hashlib
import os
from functools import cache
from pathlib import Path

import pytest
from conftest import ROOT

from lumixfw import patch as gf1

STOCK = Path(os.environ.get("GF1_STOCK") or ROOT.parent / "firmware" / "gf1-1.22" / "GF1__122.bin")
needs_stock = pytest.mark.skipif(not STOCK.is_file(), reason="no stock GF1 image (set $GF1_STOCK)")
CURVE = 0x7FA000 + 14  # first slope of a film mode's tone curve


@cache
def stock() -> bytes:
    return STOCK.read_bytes()


@cache
def patched(build: int | None = gf1.PATCHED_BUILD) -> bytes:
    return gf1.patch(stock(), [(CURVE, b"\x12\x34")], build)


def camera_accepts_checksums(raw: bytes) -> bool:
    slots = [0] * 16
    for f in range(0, len(raw), 34):
        total = 0
        for c in range(16):
            v = raw[f + 2 * c] << 8 | raw[f + 2 * c + 1]
            total += v
            slots[(2 * c) & 0xF] += v  # FUN_400c8695: only the 8 even slots are ever used
        if (~total + 1) & 0xFFFF != raw[f + 32] << 8 | raw[f + 33]:
            return False
    return not any(s & 0xFFFF for s in slots)


def changed_frames(raw: bytes) -> list[int]:
    return [i // 34 for i in range(0, len(raw), 34) if raw[i:i + 34] != stock()[i:i + 34]]


@needs_stock
def test_no_edit_gives_the_stock_file_back():
    assert hashlib.sha256(gf1.patch(stock(), [], None)).hexdigest() == gf1.STOCK_SHA256


@needs_stock
def test_edit_changes_its_frame_the_header_and_the_trailer_only():
    last = len(stock()) // 34 - 1
    assert len(patched()) == len(stock())
    assert changed_frames(patched(None)) == [CURVE // 32, last]
    assert changed_frames(patched()) == [gf1.HEADER // 32, CURVE // 32, last]
    a, b = gf1.deframe(stock()), gf1.deframe(patched())
    assert {i for i in range(gf1.BODY) if a[i] != b[i]} == {CURVE, CURVE + 1, gf1.BUILD, gf1.FLOOR}
    assert b[CURVE:CURVE + 2] == b"\x12\x34"


@needs_stock
def test_checksums_pass_and_a_damaged_file_fails():
    assert camera_accepts_checksums(stock())
    assert camera_accepts_checksums(patched())
    damaged = bytearray(patched())
    damaged[5000] ^= 1
    assert not camera_accepts_checksums(bytes(damaged)) and gf1.verify(bytes(damaged))
    # every frame check right but the stock trailer: only the column sums can see it
    swapped = patched()[:-34] + stock()[-34:]
    assert not camera_accepts_checksums(swapped)
    assert len(gf1.verify(swapped)) == 1 and "column" in gf1.verify(swapped)[0]


@needs_stock
def test_header_check_lets_the_patch_in_and_the_stock_file_back():
    old, new, plain = (gf1.deframe(x) for x in (stock(), patched(), patched(None)))
    assert gf1.header(old) == {"version": 0x122, "build": 0x30, "model": 0xB3, "word_ac": 0x04202122, "floor": 0x30}
    assert gf1.gate(old, old) == gf1.gate(plain, old) == 0xE0  # why the header has to change
    assert gf1.gate(new, old) == 0x31
    assert gf1.gate(old, new) == 0x31
    # a second patch needs another build word
    assert gf1.gate(new, new) == 0x10 and not gf1.accepts(0x10)
    second = gf1.deframe(patched(0x32))
    assert gf1.accepts(gf1.gate(second, new)) and gf1.accepts(gf1.gate(new, second))


@needs_stock
@pytest.mark.parametrize("edits, build, message", [
    ([(gf1.BODY - 1, b"\0\0")], 0x31, "outside"),
    ([(-4, b"\0")], 0x31, "outside"),
    ([(CURVE, b"")], 0x31, "empty"),
    ([(0x69F, b"\0\0")], 0x31, "header"),
    ([(0x1000, b"\0")], 0x31, "0x1000 is not in a film"),
    ([(0x760000, b"\0")], 0x31, "not in a film"),
    ([(0x7F2840, b"\0")], 0x31, "not in a film"),
    ([(0x7F4000, b"\0")], 0x31, "not in a film"),
    ([(0x7F72DF, b"\0\0")], 0x31, "0x7f72df is not"),
    ([(0x7F72FF, b"\0\0")], 0x31, "0x7f7300 is not"),
    ([(0x7FB5CE, b"\0")], 0x31, "not in a film"),  # the key thresholds
    ([(0x7F9BFF, b"\0\0")], 0x31, "0x7f9bff is not"),
    ([(0x7FA1E0, bytes(32))], 0x31, "0x7fa1ea is not"),  # off the end of the last curve of a group
    ([(0x7FA2C0, bytes(25))], 0x31, "0x7fa2d8 is not"),  # into the gap between two colour tables
    ([(0x7FABF8, b"\0")], 0x31, "not in a film"),
    ([(0x4A363F, b"\0\0")], 0x31, "0x4a363f is not"),
    ([(0x4A3C4D, b"\0\0")], 0x31, "0x4a3c4e is not"),
    ([(CURVE, b"\0\0"), (CURVE + 1, b"\0")], 0x31, "overlaps"),
    ([], 0x30, "above the stock build"),
])
def test_refused_edits(edits, build, message):
    with pytest.raises(gf1.Gf1Error, match=message):
        gf1.patch(stock(), edits, build)


def test_codes_the_update_screen_takes():
    """0x4004AA92: goes on if code & 0x30 is 0x30 and code & 3 is not 0."""
    assert {c for c in (0x10, 0x31, 0x33, 0x80, 0x90, 0xA0, 0xB0, 0xD0, 0xE0) if gf1.accepts(c)} == {0x31, 0x33}


@needs_stock
def test_boot_copies_the_film_tables_from_the_edited_place():
    """FUN_400c6f5c: copy(RAM 0x74003CB4, flash 0x407F4000, 0x8000), so 0x7FA000 lands at 0x74009CB4."""
    code = gf1.deframe(stock())[0xC6FD8:0xC6FEA]
    assert code == bytes.fromhex("fcdcb43c0074 fcdd00407f40 fccc00800000")


def test_only_the_stock_file_is_patched():
    with pytest.raises(gf1.Gf1Error, match="not the stock"):
        gf1.patch(bytes(34), [])


@needs_stock
def test_the_tables_are_the_ones_the_code_points_at():
    """Every `mov imm32, Dn` in FUN_7bc86360 and FUN_7bc871d6 that points into these areas is the start of a table
    in the list, and every table is pointed at."""
    code = gf1.deframe(stock())[0x596360:0x59723B]
    seen = set()
    for i in range(len(code) - 5):
        if code[i] == 0xFC and code[i + 1] & 0xFC == 0xCC:
            v = int.from_bytes(code[i + 2:i + 6], "little")
            if 0x740098B4 <= v < 0x7400A8B4:
                seen.add(v - 0x74009CB4 + 0x7FA000)
            elif 0x74006F94 <= v < 0x74006FB4:  # Standard's second set
                seen.add(v - 0x74009CB4 + 0x7FA000)
            elif 0x404A3640 <= v < 0x404A3C4E:
                seen.add(v - 0x40000000)
    assert seen == {s for s, _, _ in gf1.FILM_TABLES} - {gf1.BW_TINT, gf1.NOSTALGIC_WB}
    # the tint's two words: the only place in the image that names them is FUN_7bc78bc3's load of each
    image = gf1.deframe(stock())
    for word, code in (gf1.BW_TINT, 0x588C35), (gf1.BW_TINT + 2, 0x588C41):
        ram = (word - 0x7FA000 + 0x74009CB4).to_bytes(4, "little")
        assert image.count(ram) == 1 and image.find(ram) == code


@needs_stock
def test_nostalgics_white_balance_bytes():
    """FUN_7bc7c50f: `cmp 4, film mode; bne`, then each byte once, and nothing else in the image names them."""
    image = gf1.deframe(stock())
    assert image[0x58C954:0x58C95B] == bytes.fromhex("f8411e a004 c91f")
    for at, code in (gf1.NOSTALGIC_WB, 0x58C960), (gf1.NOSTALGIC_WB + 1, 0x58C972):
        ram = (at - 0x7FA000 + 0x74009CB4).to_bytes(4, "little")
        assert image.count(ram) == 1 and image.find(ram) == code
    assert image[gf1.NOSTALGIC_WB:gf1.NOSTALGIC_WB + 2] == bytes([108, 90])
    for at in gf1.NOSTALGIC_WB - 1, gf1.NOSTALGIC_WB + 2:  # the neighbours belong to other things
        with pytest.raises(gf1.Gf1Error, match="not in a film mode table"):
            gf1.patch(stock(), [(at, b"\x64")])


@needs_stock
def test_standards_second_set_is_used_by_the_film_mode_code_only():
    """So an edit there changes nothing else: each address occurs once in the image, in FUN_7bc86360."""
    image = gf1.deframe(stock())
    for ram in 0x74006F94, 0x74006FA4:
        at = image.find(ram.to_bytes(4, "little"))
        assert image.count(ram.to_bytes(4, "little")) == 1 and 0x596360 <= at < 0x59723B
    first = gf1.STANDARD_PASM[0]
    assert [s for s, _, _ in gf1.FILM_TABLES if first <= s < gf1.STANDARD_PASM[1]] == [first, first + 16]


@pytest.mark.parametrize("places, said", [
    ([0x7FA200], "P, A, S and M will not show"),
    ([0x7FA29F], "P, A, S and M will not show"),
    ([0x7F72E0], "only Standard's second"),
    ([0x7FA240, 0x7F72FF], None),
    ([0x7FA000, 0x7FA600, 0x7FA6C0], None),  # a curve, Nature's gains and 24-byte table
    ([0x7FA2C0], "24-byte tungsten"),
    ([0x7FA3F7], "24-byte daylight"),
    ([0x7FA2C0, 0x7FA360], "24-byte tungsten"),  # the middle one of the other light does not help
    ([0x7FA2C0, 0x7FA340, 0x7FA3E0, 0x7FA377], None),
    ([0x7FA340], None),
])
def test_note_about_standards_two_sets(places, said):
    got = gf1.warnings([(at, b"\0") for at in places])
    assert len(got) == (said is not None) and all(said in g for g in got)


def test_both_kinds_of_note_can_come_together():
    assert len(gf1.warnings([(0x7FA200, b"\0"), (0x7FA2C0, b"\0"), (0x7FA2E0, b"\0")])) == 3


@needs_stock
def test_tables_do_not_overlap_and_each_can_be_edited_whole():
    t = gf1.FILM_TABLES
    assert all(a[1] <= b[0] for a, b in zip(t, t[1:]))
    out = gf1.deframe(gf1.patch(stock(), [(s, b"\x5a" * (e - s)) for s, e, _ in t]))
    assert all(out[s:e] == b"\x5a" * (e - s) for s, e, _ in t)
    # tables that touch can be written in one go
    gf1.patch(stock(), [(0x4A3640, bytes(0x4A3C4E - 0x4A3640))])


@needs_stock
def test_command(tmp_path, capsys):
    """patch, check and deframe from the command line, on a copy; the input file is never written."""
    copy, out, flat = tmp_path / "copy.bin", tmp_path / "new" / "out.bin", tmp_path / "flat.bin"
    copy.write_bytes(stock())
    with pytest.raises(SystemExit, match="not overwritten"):
        gf1.main(["patch", "--stock", str(copy), "--out", str(copy)])
    with pytest.raises(SystemExit, match="not overwritten"):
        gf1.main(["deframe", str(copy), str(copy)])
    assert copy.read_bytes() == stock()
    gf1.main(["patch", "--stock", str(copy), "--edit", f"{CURVE:#x}=1234", "--out", str(out)])
    assert out.read_bytes() == patched()
    said = capsys.readouterr().out
    assert "NOT TESTED" in said and "gf1ahx" in said
    gf1.main(["tables"])
    assert "0x7fa000  70 bytes  tone curve" in capsys.readouterr().out
    gf1.main(["check", str(out), "--camera", str(copy)])
    assert "0x31, accepted" in capsys.readouterr().out
    gf1.main(["deframe", str(out), str(flat)])
    assert flat.read_bytes() == gf1.deframe(patched())
    for f in (copy, out, flat):  # pytest keeps its folders: leave no image behind
        f.unlink()


@needs_stock
def test_tint_words_are_written_as_the_stock_pairs_are():
    """The My Color pairs sit just before the black and white one, so the names must give their exact bytes."""
    image = gf1.deframe(stock())
    assert gf1.tint("sepia") == (gf1.BW_TINT, image[0x7F94A8:0x7F94AC])
    assert gf1.tint("Monochrome") == (gf1.BW_TINT, image[0x7F94A0:0x7F94A4])
    assert gf1.tint("0,0") == (gf1.BW_TINT, image[0x7F94AC:0x7F94B0])


@needs_stock
def test_tint_changes_only_its_own_words(tmp_path):
    f, out = tmp_path / "stock.bin", tmp_path / "out.bin"
    f.write_bytes(stock())
    gf1.main(["patch", "--stock", str(f), "--bw-tint=-4,6", "--stock-header", "--out", str(out)])
    raw = out.read_bytes()
    assert camera_accepts_checksums(raw)
    a, b = gf1.deframe(stock()), gf1.deframe(raw)
    assert {i for i in range(gf1.BODY) if a[i] != b[i]} == {gf1.BW_TINT, gf1.BW_TINT + 2}
    assert b[gf1.BW_TINT:gf1.BW_TINT + 4] == bytes.fromhex("fc000600")


@needs_stock
@pytest.mark.parametrize("at, size", [(0x7F94A8, 4), (0x7F94AA, 4), (0x7F94AC, 6), (0x7F94B0, 2)])
def test_the_words_around_the_tint_stay_shut(at, size):
    with pytest.raises(gf1.Gf1Error, match="not in a film mode table"):
        gf1.patch(stock(), [(at, bytes(size))])


@pytest.mark.parametrize("text", ["", "red", "1", "1,2,3", "33,0", "0,-33", "1.5,2"])
def test_bad_tints_are_refused(text):
    with pytest.raises(argparse.ArgumentTypeError):
        gf1.tint(text)
