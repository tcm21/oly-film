"""The GF1 recovery file against a model of the camera's reader (FUN_400c86d4, FUN_400c8904, FUN_400c87c6),
written from the firmware and not from lumixfw.ahx. No real camera is involved."""

from functools import cache

import pytest
from test_gf1 import STOCK, needs_stock, stock

from lumixfw import ahx as gf1ahx
from lumixfw import patch as gf1

# one process: the recovery file (`recovery`) takes seconds to make and most of them use it
pytestmark = [needs_stock, pytest.mark.xdist_group("gf1ahx")]


def _digits(a: int, b: int) -> int:  # FUN_400c87c6
    hi = a - (0x30 if 0x30 <= a < 0x3A else 0x57 if a >= 0x61 else 0x37)
    lo = b - (0x30 if 0x30 <= b <= 0x39 else 0x57 if a >= 0x61 else 0x37)
    return (hi * 16 | lo & 0xF) & 0xFF


PAIR = {bytes([a, b]): _digits(a, b) for a in range(256) for b in range(256)}


def camera_line(buf: bytes, at: int, expected: int, ram: bytearray) -> int:  # FUN_400c8904
    if buf[at] != 0x53:
        return 0
    if buf[at + 1] != 0x33:
        return 7
    count = total = PAIR[buf[at + 2:at + 4]]
    address = 0
    for i in range(at + 4, at + 12, 2):
        v = PAIR[buf[i:i + 2]]
        address, total = address << 8 | v, total + v
    if address != expected:
        return 0
    i = at + 12
    for n in range(count - 5):  # stored before the checksum is looked at
        ram[address + n] = v = PAIR[buf[i:i + 2]]
        total, i = total + v, i + 2
    return 0x33 if PAIR[buf[i:i + 2]] == 0xFF - (total & 0xFF) and buf[i + 2:i + 4] == b"\r\n" else 0


def camera_reads(raw: bytes) -> bytes | None:
    """What the camera would go on to flash, or None if it refuses the file. 0xEE marks RAM it never filled."""
    if len(raw) < 0x600010:
        return None
    ram, buf = bytearray(b"\xee") * 0x810000, bytearray(0x1E00 + 64)
    address, pos, left, done = 0, 0, len(raw), False
    while left > 0:
        size = min(left, 0x1E00)
        buf[:size] = raw[pos:pos + size]  # the rest keeps the last block's text
        text = bytes(buf)
        pos, left, at = pos + size, left - size, 0
        while at < size:
            kind = camera_line(text, at, address, ram)
            address, at = address + 16, at + 48
            if kind != 0x33:
                done = left == 0 and at >= size
                break
        if kind != 0x33:
            break
    return bytes(ram[:0x800000]) if done else None


@cache
def image() -> bytes:
    return gf1.deframe(stock())[:0x800000]


@cache
def recovery() -> bytes:
    return gf1ahx.encode(image())


def own_dump() -> bytearray:
    d = bytearray(image())
    for at in 0x7F0000, 0x7F2000:
        d[at + 0x2F8] = 1
    d[0x760000:0x760010] = b"camera's own set"
    d[0x7F4000:0x7F400D] = b"serial number"
    return d


def test_the_camera_gets_the_whole_image():
    raw = recovery()
    assert len(raw) == 25_165_840
    assert raw[:48] == b"S31500000000" + image()[:16].hex().upper().encode() + raw[44:46] + b"\r\n"
    assert raw[-16:] == b"S70500000000FA\r\n"
    assert camera_reads(raw) == image()
    assert gf1ahx.decode(raw) == image()


def test_a_file_cut_inside_a_line_fools_the_camera_but_not_the_check():
    """Why the copy on the card must be checked: a copy that stops at a cluster ends inside a line."""
    cut = recovery()[:700 * 0x8000]
    got = camera_reads(cut)
    assert got is not None and got != image() and got[-1] == 0xEE
    with pytest.raises(gf1.Gf1Error, match="cut off"):
        gf1ahx.decode(cut)
    assert camera_reads(recovery()[:500_000 * 48]) is None  # at the end of a line it does notice


@pytest.mark.parametrize("at, new", [(48 * 1000 + 20, b"X"), (48 * 1000 + 46, b"\n"), (25_165_839, b"\r"), (4, b"1")])
def test_damage_is_found(at, new):
    raw = bytearray(recovery())
    assert raw[at:at + 1] != new
    raw[at:at + 1] = new
    with pytest.raises(gf1.Gf1Error, match="damaged"):
        gf1ahx.decode(bytes(raw))


def test_command_line_with_the_cameras_own_dump(tmp_path, capsys):
    dump, out = tmp_path / "flash.bin", tmp_path / "card" / "GF1.AHX"
    dump.write_bytes(own_dump())
    gf1ahx.main(["make", "--stock", str(STOCK), "--dump", str(dump), "--out", str(out)])
    assert "note" not in capsys.readouterr().out
    assert camera_reads(out.read_bytes()) == own_dump()
    gf1ahx.main(["check", str(out), "--stock", str(STOCK), "--dump", str(dump)])
    assert "complete" in capsys.readouterr().out
    with pytest.raises(SystemExit, match="not made from"):
        gf1ahx.main(["check", str(out), "--stock", str(STOCK)])
    with pytest.raises(SystemExit, match="not overwritten"):
        gf1ahx.main(["make", "--stock", str(STOCK), "--out", str(out)])


def test_stock_content_warns(tmp_path, capsys):
    gf1ahx.main(["make", "--stock", str(STOCK), "--out", str(tmp_path / "GF1.AHX")])
    said = capsys.readouterr().out
    assert "replaces the camera's settings" in said and "INITIAL SETTINGS not done" in said


@pytest.mark.parametrize("name", ["GF1E.AHX", "gf1e.ahx"])
def test_the_dangerous_name_is_refused(tmp_path, name):
    with pytest.raises(SystemExit, match="adjustment data"):
        gf1ahx.main(["make", "--stock", str(STOCK), "--out", str(tmp_path / name)])
    assert not (tmp_path / name).exists()


def spoil(at: int, new: bytes):
    d = own_dump()
    d[at:at + len(new)] = new
    return bytes(d)


@pytest.mark.parametrize("make, why", [
    (lambda: spoil(0x7FA00E, b"\x12\x34"), "not Panasonic's"),  # a patched film table
    (lambda: spoil(0x1000, b"\x12\x34\x56"), "not Panasonic's"),
    (lambda: spoil(0x6A0, b"\x20"), "not from a GF1 on 1.22"),
    (lambda: spoil(0x7F0002, b"\0\0")[:0x7F2002] + b"\0\0" + spoil(0, b"")[0x7F2004:], "neither copy"),
    (lambda: bytes(own_dump()[:-16]), "bytes, not"),
])
def test_only_a_good_stock_dump_is_taken(make, why):
    with pytest.raises(gf1.Gf1Error, match=why):
        gf1ahx.check_dump(make(), image())


def test_one_valid_copy_of_the_settings_is_enough():
    gf1ahx.check_dump(spoil(0x7F0002, b"\0\0"), image())


def test_patched_update_file_is_refused(tmp_path):
    p = tmp_path / "GF1__122.bin"
    p.write_bytes(gf1.patch(stock(), [(0x7FA00E, b"\x12\x34")]))
    with pytest.raises(SystemExit, match="not the stock"):
        gf1ahx.main(["make", "--stock", str(p), "--out", str(tmp_path / "GF1.AHX")])
