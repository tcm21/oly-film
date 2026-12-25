"""Movies on the GF1: manual exposure with the dial on C1, and open gate (manual_movies and open_gate in lumixfw/patch.py). Whole
functions of Panasonic's firmware run in the simulator (fwsim.py), with the change and without. Both work on a camera (GF1 tests 14 and 15)."""

import struct
from functools import cache

import numpy as np
import pytest
from conftest import needs_toolchain
from fwsim import Firmware
from test_gf1 import STOCK, camera_accepts_checksums, changed_frames, needs_stock, stock

from lumixfw import patch as gf1

SIZES = gf1.OPEN_GATE
CHANGES = {"manual": gf1.manual_movies(), **{size: gf1.open_gate(size) for size in SIZES}}
P, A, S, M, SCENE, MY_COLOR = 0x0B, 0x10, 0x11, 0x12, 4, 0x34  # shooting modes
C1, C2, MOVIE_P = 0x17, 0x18, 13  # dial positions
VGA, HD = 2, 4  # the recorder's sizes; the quality numbers are 7 and 11


@cache
def image(*edits) -> bytes:
    data = bytearray(gf1.deframe(stock()))
    for at, new in edits:
        data[at:at + len(new)] = new
    return bytes(data)


def steps(*rows: tuple[int, int, int]) -> bytes:
    """Quality steps as the firmware keeps them: least buffer left, KB a frame, compression table."""
    return b"".join(struct.pack("<IHH", *row) for row in rows)


def changed(name: str, without: int | None = None) -> bytes:
    """The image with this change, or with one of its edits left out."""
    return image(*(e for e in CHANGES[name] if e[0] != without))


# --- the patcher -------------------------------------------------------------------------------

@needs_stock
def test_what_they_replace():
    old = {gf1.MANUAL_FLAG: "fca9d9330074", gf1.MANUAL_KEEP: "fcabd91d0074", **dict.fromkeys(gf1.MANUAL_SHOWN, "fad00401"),
           gf1.GATE_DRIVE: "14", gf1.GATE_WINDOW: "4b", gf1.GATE_WIDTH: "8002", gf1.GATE_HEIGHT: "e001", gf1.GATE_BUFFER: "803a0900",
           gf1.GATE_END: "fca0646b12742cde03fa708000fca0646b12742c0604",
           gf1.GATE_VALID: "fca0646b12742c0604fa709000fca0646b1274",
           gf1.GATE_LINE: "2003", gf1.GATE_ROOM: "00000400", gf1.GATE_PART: struct.pack("<4I", 0, 0, 1334, 1000).hex(),
           gf1.GATE_STEPS: steps((0, 48, 112), (16, 40, 138), (12, 36, 146), (8, 32, 152)).hex()}
    for edits in CHANGES.values():
        assert {at: len(new) for at, new in edits} == {at: len(old[at]) // 2 for at, _ in edits}
        assert all(image()[at:at + len(new)].hex() == old[at] for at, new in edits)
    assert image()[0x4C8B00:][:40] == steps(*gf1.HD_STEPS, (0, 0, 0))  # stock HD's, and the end of the list


@needs_stock
@pytest.mark.parametrize("name", CHANGES)
def test_a_change_is_let_in_whole_or_not_at_all(name):
    edits = CHANGES[name]
    raw = gf1.patch(stock(), edits, None)
    assert camera_accepts_checksums(raw)
    want = {(at + i) // 32 for at, new in edits for i, byte in enumerate(new) if byte != image()[at + i]}
    assert set(changed_frames(raw)) == want | {len(stock()) // 34 - 1}
    assert gf1.patch(stock(), edits[::-1], None) == raw
    for i, (at, new) in enumerate(edits):  # one missing, one with a bit changed, one a byte off: then none is let in
        for wrong in [], [(at, new[:-1] + bytes([new[-1] ^ 1]))], [(at + 1, new)]:
            assert gf1._is_movie(edits[:i] + wrong + edits[i + 1:]) == []
    for wrong in edits[1:], edits[:-1], [(edits[0][0], edits[0][1] + gf1.NOP), *edits[1:]], [*edits, edits[0]]:
        with pytest.raises(gf1.Gf1Error):
            gf1.patch(stock(), wrong, None)


@needs_stock
def test_together_with_looks_but_only_one_size():
    looks = [(0x7FA000 + 14, b"\x12\x34"), gf1.gains({"vibrant": (30, -20)}), *gf1.exposure(gf1.EXPOSURE_AT)]
    edits = looks + CHANGES["manual"] + CHANGES[SIZES[0]]
    data = gf1.deframe(gf1.patch(stock(), edits))
    assert all(data[at:at + len(new)] == new for at, new in edits)
    with pytest.raises(gf1.Gf1Error, match="overlap"):
        gf1.patch(stock(), CHANGES[SIZES[0]] + CHANGES[SIZES[1]])


def test_the_notes_about_them():
    for name, edits in CHANGES.items():
        assert ["has never run on a camera" in w for w in gf1.warnings(edits)] == [name != "manual"]
    assert gf1.warnings([]) == []
    with pytest.raises(gf1.Gf1Error):
        gf1.open_gate("1280x960")


@needs_stock
def test_the_command(tmp_path, capsys):
    out = tmp_path / "GF1__122.bin"
    gf1.main(["patch", "--stock", str(STOCK), "--manual-movies", "--open-gate", "960x720", "--out", str(out)])
    assert out.read_bytes() == gf1.patch(stock(), CHANGES["manual"] + CHANGES["960x720"])
    assert capsys.readouterr().out.count("note: this file changes code") == 2


# --- open gate, in the simulator ---------------------------------------------------------------

def formats(fw: Firmware) -> dict:
    """The sensor drive (FUN_400b175e) for every region, movie format and quality."""
    out = {}
    for region in range(2):
        fw.poke(0x74001FAC, region, 2)
        for country in range(0x100, 0x118):
            fw.poke(0x74001FAE, country, 2)
            for jpeg, qualities in (1, range(4, 12)), (0, range(4)):
                for q in qualities:
                    fw.poke(0x74276E8B, bytes([q, q, jpeg]))
                    out[region, country, jpeg, q] = fw.call(0x400B175E)
    return out


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("size", SIZES)
def test_only_vga_takes_another_drive(tmp_path, size):
    old, new = Firmware(image()), Firmware(changed(size))
    a, b = formats(old), formats(new)
    old.run(tmp_path)
    new.run(tmp_path)
    assert {r.d0 for r in a.values()} == {1, 2, 3, 4, 5, 6}
    for (region, country, jpeg, q), r in a.items():
        assert b[region, country, jpeg, q].d0 == (2 if jpeg and q == 7 else r.d0)


def windows(fw: Firmware) -> dict:
    """The picture window (FUN_7bc4b3a6) by format, quality, state, change of drive and photo size: 0x10E is 4:3, 0x307 is 16:9."""
    for at in 0x7BCA736D, 0x400B6CAA, 0x400B57D2, 0x400B8EDB, 0x400B8EEB:  # the conditions for another drive: all met
        fw.spy(at, 1)
    fw.spy(0x400B1429)  # goes on to the next stage of the change
    out = {}
    for jpeg, qualities in (1, range(4, 12)), (0, range(1, 4)):
        for q in qualities:
            fw.poke(0x74276E8B, bytes([q, q, jpeg]))
            fw.poke(0x74126304, 0, 4)
            fw.call(0x400B1626)  # takes the format's drive, and notes for the window whether it is a fine one
            for state in range(4):
                fw.poke(0x74276E90, state, 1)
                for stage in range(2):
                    fw.poke(0x74126304, stage, 4)
                    for photo in 0x10E, 0x307, 0x123:
                        fw.poke(0x74276E3E, photo, 2)
                        out[jpeg, q, state, stage, photo] = fw.call(0x7BC4B3A6)
    return out


@needs_stock
@needs_toolchain
def test_the_window_stays_what_the_format_asks_for(tmp_path):
    """4:3 for VGA on the fine drive too. With the drive changed and not the window, a movie started from a photo mode is 16:9."""
    old, new, half = Firmware(image()), Firmware(changed("960x720")), Firmware(changed("960x720", without=gf1.GATE_WINDOW))
    a, b, c = windows(old), windows(new), windows(half)
    for fw in old, new, half:
        fw.run(tmp_path)
    assert {k: r.d0 for k, r in a.items()} == {k: r.d0 for k, r in b.items()}
    wrong = {k for k, r in a.items() if c[k].d0 != r.d0}
    assert wrong == {(1, 7, 0, 1, photo) for photo in (0x10E, 0x307, 0x123)}
    assert {a[k].d0 & 0xFFFF for k in wrong} == {0x10E} and {c[k].d0 & 0xFFFF for k in wrong} == {0x307}


def sensor_parts(img: bytes, tmp_path) -> dict:
    """First and last column, first and last line that the camera takes from the sensor (FUN_400b619f), for each of its sensor modes and
    each shape of the picture."""
    fw, made = Firmware(img), 0x742B0000
    fw.kernel()
    out = {}
    for mode in range(7):
        for shape in 0x10E, 0x20A, 0x307, 0x409:  # 4:3, 3:2, 16:9, 1:1
            fw.poke(made, bytes(0x300))
            fw.poke(made + 0x40, mode, 4)
            fw.poke(0x74147108, bytes(0x50))
            fw.poke(0x74126394, 1, 1)  # work it out anew
            fw.poke(0x74276E0A, shape, 2)
            fw.call(0x400B619F, d0=1, a0=made)
            out[mode, shape] = fw.peek(made + 0x124, 8)
    fw.run(tmp_path)
    return {k: struct.unpack("<4H", m.raw) for k, m in out.items()}


@needs_stock
@needs_toolchain
def test_the_part_of_the_sensor(tmp_path):
    """Stock's window for 4:3 goes to line 1057, ours to 1031."""
    old, new = sensor_parts(image(), tmp_path), sensor_parts(changed("1216x912"), tmp_path)
    fine = {(mode, 0x10E) for mode in (2, 3, 4)}  # every third line, 4:3: no stock movie
    assert {k for k in old if old[k] != new[k]} == fine
    for k in fine:
        (left, right, top, bottom), was = new[k], old[k]
        assert was == (1297, 2630, 58, 1057) and (right - left + 1, bottom - top + 1) == gf1.SENSOR_PART[2:]
        assert bottom == 1031 and abs(left + right - sum(was[:2])) <= 2 and abs(top + bottom - sum(was[2:])) <= 2
        assert abs((right - left + 1) / (bottom - top + 1) - 4 / 3) < 1e-3
    assert gf1.SENSOR_PART[:2] == (36, 26) and all(v % 2 == 0 for v in gf1.SENSOR_PART)  # placed as stock's smaller windows are
    assert sensor_parts(changed("1216x912", without=gf1.GATE_PART), tmp_path) == old


def frame_ends(img: bytes, tmp_path, early: int = 0, zoom: int = 0) -> dict:
    """For each sensor mode and shape: the picture's last line, the two lines that end the frame, the last valid line, and all the front end's values.
    early=1 sets the flag with which stock ends the frame at its top instead; zoom is the digital zoom (0, 2, 3 or 4)."""
    fw, made = Firmware(img), 0x742B0000
    fw.kernel()
    fw.poke(0x742BC168 + 0x35, early, 1)
    fw.poke(0x74276E1C, zoom, 1)
    out = {}
    for mode in range(7):
        for shape in 0x10E, 0x20A, 0x307, 0x409:
            fw.poke(made, bytes(0x300))
            fw.poke(made + 0x40, mode, 4)
            fw.poke(0x74147108, bytes(0x50))
            fw.poke(0x74126394, 1, 1)
            fw.poke(0x74276E0A, shape, 2)
            fw.call(0x400B619F, d0=1, a0=made)
            out[mode, shape] = fw.peek(made + 0x12A, 2), fw.peek(0x7412C66C, 4), fw.peek(0x7412C65A, 2), fw.peek(0x7412C5D8, 0x340)
    fw.run(tmp_path)
    return {k: (*struct.unpack("<4H", last.raw + end.raw + valid.raw), rest.raw) for k, (last, end, valid, rest) in out.items()}


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("zoom", (0, 2, 3, 4))
def test_the_frame_ends_after_the_picture(tmp_path, zoom):
    """Stock ends it at line 990 in the fine modes, which cut off every shape but 16:9 (GF1 test 15). HD and WVGA stay as they are, and
    digital zoom, which takes a smaller window, changes nothing."""
    without = changed("1216x912", without=gf1.GATE_END)
    old, new = frame_ends(without, tmp_path, 0, zoom), frame_ends(changed("1216x912"), tmp_path, 0, zoom)
    assert old[2, 0x10E][1:3] == (990, 1030) and new[2, 0x10E][1:3] == (1188, 1228)
    assert old[2, 0x307][1:3] == new[2, 0x307][1:3] == (990, 1030)
    assert zoom or (new[2, 0x10E][0], new[2, 0x307][0]) == (1031, 931)
    assert {k for k in old if old[k] != new[k]} == {(2, shape) for shape in (0x10E, 0x20A, 0x409)}  # mode 2 is Motion JPEG's
    for k, (last, end, latch, _, rest) in new.items():
        if k[0] in (0, 1, 2):
            assert last < end < latch < (646 if k[0] == 0 else 1292)
        at = 0x7412C66C - 0x7412C5D8  # nothing but the two lines is changed
        assert rest[:at] + rest[at + 4:] == old[k][4][:at] + old[k][4][at + 4:]
    assert frame_ends(changed("1216x912"), tmp_path, 1, zoom) == (top := frame_ends(without, tmp_path, 1, zoom))
    assert top[2, 0x10E][1:3] == (18, 36)


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("zoom", (0, 2, 3, 4))
def test_the_valid_lines_reach_the_sensors_last_row(tmp_path, zoom):
    """Stock's range ends at 1030 in the fine modes, before a 4:3 picture does. The sensor's last row is at 42 + 3092 / 3 = 1072."""
    without = changed("1216x912", without=gf1.GATE_VALID)
    old, new = frame_ends(without, tmp_path, 0, zoom), frame_ends(changed("1216x912"), tmp_path, 0, zoom)
    assert old[2, 0x10E][3] == 1030 and new[2, 0x10E][3] == 1080
    assert {k for k in old if old[k] != new[k]} == {(2, shape) for shape in (0x10E, 0x20A, 0x409)}  # so not HD and WVGA
    at = 0x7412C65A - 0x7412C5D8  # nothing but this one line is changed
    assert all(new[k][4][:at] + new[k][4][at + 2:] == old[k][4][:at] + old[k][4][at + 2:] for k in old)


def recorder(fw: Firmware, size: int) -> dict:
    """The recorder's picture size (FUN_40150f67), buffers in its 54 MB (FUN_4015234d) and quality steps for one of its sizes."""
    pool, free = 0x74126BB4 + 11 * 0x24, 0x742B0000  # its only block is free
    fw.poke(free, 0x74A00000, 4)
    fw.poke(pool, struct.pack("<9I", free, free, free, 1, 0x3600000, 0, 0, 0, 0))
    fw.poke(0x74227800, 7, 4)
    fw.poke(0x74227804, size, 4)
    fw.call(0x40150F67, d0=7, d1=size, a0=1)
    fw.poke(0x742277B8, 0x74226D9C, 4)
    got = {"size": fw.peek(0x74226DC4, 8), "made": fw.call(0x4015234D), "buffers": fw.peek(0x74127820, 0x20), "line": fw.peek(0x742243E0, 4),
           "ring": fw.peek(0x74226C94, 12)}
    fw.call(0x401514E3, a0=free, a1=free + 2, d0=size)  # the first quality step: table, KB
    quality = [fw.peek(free, 4)]
    for left, _, _ in gf1.HD_STEPS[1:]:  # the next ones, as the space for finished frames runs out
        fw.call(0x40151517, a0=free, a1=free + 2, d0=left - 1)
        quality.append(fw.peek(free, 4))
    return {**got, "quality": quality}


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("size", SIZES)
def test_the_recorder_has_room_for_the_larger_picture(tmp_path, size):
    width, height = map(int, size.split("x"))
    line, bytes_each = gf1.movie_buffer(width, height)
    old, new = Firmware(image()), Firmware(changed(size))
    a, b = ({s: recorder(fw, s) for s in range(5)} for fw in (old, new))
    old.run(tmp_path)
    new.run(tmp_path)
    for s, (w, h) in enumerate(((160, 120), (320, 240), (640, 480), (848, 480), (1280, 720))):
        assert (a[s]["size"].u32(0), a[s]["size"].u32(4)) == (w, h)  # Panasonic's, and the rule for the buffers of the large three
        starts = a[s]["buffers"]
        assert s < 2 or (a[s]["line"].u32(), starts.u32(4) - starts.u32(0)) == gf1.movie_buffer(w, h)
        if s not in (0, 1, VGA):
            assert all(a[s][k].raw == b[s][k].raw for k in ("size", "line")) and a[s]["buffers"].raw[:24] == b[s]["buffers"].raw[:24]
        assert b[s]["made"].d0 == 0  # it fits
    got = b[VGA]
    assert (got["size"].u32(0), got["size"].u32(4), got["line"].u32()) == (width, height, line)
    starts = [got["buffers"].u32(4 * i) for i in range(3)]
    assert [y - x for x, y in zip(starts, starts[1:])] == [bytes_each] * 2 and got["buffers"].u32(12) == starts[2] + bytes_each
    assert line >= width + 32 and height * 3 // 2 * line < bytes_each
    # One finished frame goes between here and the ring of finished frames; the encoder may take twice the first step's KB for it.
    tables, kb = zip(*(struct.unpack("<2H", m.raw) for m in got["quality"]))
    assert tables == tuple(table for _, _, table in gf1.HD_STEPS)
    assert all(abs(mine / hd * 1280 * 720 / (width * height) - 1) < 0.01 for mine, (_, hd, _) in zip(kb, gf1.HD_STEPS))
    assert got["ring"].u32(0) - got["buffers"].u32(24) >= 2 * kb[0] * 1024
    # Half seconds of frames that the ring holds at the last step, for a card that stalls. The code wants three.
    assert got["ring"].u32(8) >= 20 and a[HD]["ring"].u32(8) == 34


# --- manual exposure, in the simulator ---------------------------------------------------------

STATE = (0x74001CB4, 0x2000), (0x7400BC00, 0x400), (0x74120000, 0x15000), (0x74226000, 0x3000), (0x74274000, 0x5000)
AV, TV = 0x580, 0x700  # the aperture and shutter that are set, in 1/256 stop: f/6.7, 1/125
AUTO, ISO, ISO_GAIN = 0, 4, 0x1A8  # the numbers of two ISO settings, and the second one's gain in the simulated camera
LAST_GAIN = 0x222  # what the gain was before


def save_in_c1(fw: Firmware, mode: int) -> None:
    fw.poke(0x740032D6, bytes([mode, 1]))
    fw.poke(0x740033D8, bytes([P, 0]))  # as on the author's camera: movie exposure P, and the flag off


def ready(img: bytes, mode: int, tv: int = TV) -> Firmware:
    """A camera with this shooting mode saved in C1."""
    fw = Firmware(img)
    fw.kernel()
    save_in_c1(fw, mode)
    fw.poke(0x74001E1E, struct.pack("<2h", AV, tv))
    return fw


def turn(fw: Firmware, dial: int, how: int = 0) -> list:
    fw.call(0x4002FF0A, d0=dial, d1=how)
    return [fw.peek(at, size) for at, size in STATE]


def differences(a: list, b: list) -> set[int]:
    """Addresses where the camera's state differs."""
    return {at + int(i) for (at, _), x, y in zip(STATE, a, b)
            for i in np.nonzero(np.frombuffer(x.raw, np.uint8) != np.frombuffer(y.raw, np.uint8))[0]}


FLAG = {0x74001DD9, 0x7412FA5B, 0x742753B2}  # saved, live, and on its way to the exposure code
SHAPE = {0x7412EB01}  # of the live view
SHUTTER = {at + i for at in (0x7412E8E8, 0x7412EB08, 0x74132BAC) for i in range(2)}  # as the screen shows it


def live(state: list, at: int) -> int:
    """A byte of the part of the state at 0x74120000."""
    return state[2].u8(at - 0x74120000)


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("mode", [P, A, S, M, SCENE, MY_COLOR])
def test_every_other_dial_position_is_as_before(tmp_path, mode):
    """The dial goes from every position to C1 and back. Away from C1 only what the screen last showed there may differ: the shape of
    the live view, as after the Motion Picture position, and the shutter speed. With 1/4 s set, which C1 makes 1/30 for movies."""
    old, new = ready(image(), mode, 0x200), ready(changed("manual"), mode, 0x200)
    path = [(d, how) for x in range(28) for d, how in ((x, 0), (C1, 0), (x, 1), (C1, 1))]
    a, b = ([(d, turn(fw, d, how)) for d, how in path] for fw in (old, new))
    old.run(tmp_path)
    new.run(tmp_path)
    for (dial, x), (_, y) in zip(a, b):
        off = differences(x, y)
        if mode == MY_COLOR:  # has its own way in, without the flag
            assert not off
        elif dial == C1:
            assert off >= FLAG and (live(x, 0x7412FA5B), live(y, 0x7412FA5B)) == (0, 1)
            assert (live(x, 0x7412FAA3), live(y, 0x7412FAA3)) == (2, 5)
        else:
            assert off <= (SHAPE if dial in (S, M) else SHAPE | SHUTTER)


@needs_stock
@needs_toolchain
def test_the_flag_needs_both_edits(tmp_path):
    half = ready(changed("manual", without=gf1.MANUAL_KEEP), M)
    first, again = turn(half, C1), turn(half, C1)
    half.run(tmp_path)
    assert [live(x, 0x7412FA5B) for x in (first, again)] == [0, 1]  # lost while the set is loaded


@needs_stock
@needs_toolchain
def test_c2_keeps_the_flag_of_its_sets(tmp_path):
    for flag in range(2):
        old, new = ready(image(), M), ready(changed("manual"), M)
        a, b = [], []
        for fw, out in (old, a), (new, b):
            for slot, at in (1, 0x74002AD4), (2, 0x74002CD4), (3, 0x74002ED4):
                fw.poke(at + 2, bytes([M, 1]))
                fw.poke(at + 0x105, flag, 1)
                fw.poke(0x74001E00, slot, 1)
                out += turn(fw, 1), turn(fw, C2)
            fw.run(tmp_path)
        assert not any(differences(x, y) for x, y in zip(a, b)) and live(a[1], 0x7412FA5B) == flag


def exposure(img: bytes, tmp_path, dial: int, mode: int, iso: int = ISO, tv: int = TV) -> list[tuple[int, int, int]]:
    """Aperture asked of the lens, shutter and gain at four levels of light while a movie runs. From the dial on, all of it is the
    camera's own code: the state goes to the exposure's copy (FUN_7bc468bb, FUN_7bc86081), which picks the rules (FUN_7bc56c78)
    and uses them (FUN_7bc5b284)."""
    fw = ready(img, mode, tv)
    fw.spy(0x7BC5CB8A)  # sets the lens
    turn(fw, 1)
    turn(fw, dial)
    fw.call(0x7BC468BB, a0=0x74276E30)
    fw.call(0x7BC86081)
    for number in range(1, 17):
        fw.poke(0x74283930 + 2 * (number - 1), ISO_GAIN + 56 * (number - ISO), 2)  # a third of a stop apart
    fw.poke(0x74276C24, iso, 1)
    fw.poke(0x74275D8C, LAST_GAIN, 2)
    fw.poke(0x74275AD0, 5, 1)  # a movie runs
    fw.poke(0x74275FEF, 1, 1)  # a lens is there
    out = []
    for light in 0x400, 0x800, 0xC00, 0x1000:
        fw.poke(0x74275D52, light, 2)
        fw.poke(0x74275D4C, 0x900, 2)  # its smallest aperture
        fw.call(0x7BC56C78)
        fw.calls()
        fw.call(0x7BC5B284)
        out.append((fw.calls(), fw.peek(0x74275D5C, 2), fw.peek(0x74275D8C, 2)))
    fw.run(tmp_path)
    return [(next(c.d0 for c in calls if c.at == 0x7BC5CB8A), tv.s16(), sv.s16()) for calls, tv, sv in out]


@needs_stock
@needs_toolchain
def test_the_light_no_longer_moves_what_is_set(tmp_path):
    auto = exposure(image(), tmp_path, MOVIE_P, M)
    for mode in P, A, S, M:
        before, after = exposure(image(), tmp_path, C1, mode), exposure(changed("manual"), tmp_path, C1, mode)
        av, tv, sv = zip(*after)
        assert len(set(before)) == 4 and TV not in {t for _, t, _ in before}  # Panasonic's: automatic, whatever is saved in C1
        assert (set(av) == {AV}) == (mode in (A, M)) and (set(tv) == {TV}) == (mode in (S, M))
        assert set(sv) == {ISO_GAIN} and (len(set(after)) == 1 if mode == M else len(set(after)) > 2)  # the rest follows the light
    assert exposure(changed("manual"), tmp_path, MOVIE_P, M) == auto
    assert set(exposure(changed("manual"), tmp_path, C1, M, AUTO)) == {(AV, TV, LAST_GAIN)}  # ISO AUTO stays where it was


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("tv", [0x200, 0x4000])
def test_a_quarter_second_and_b_become_a_thirtieth(tmp_path, tv):
    assert {(av, t) for av, t, _ in exposure(changed("manual"), tmp_path, C1, M, tv=tv)} == {(AV, 0x500)}


def rear_dial(img: bytes, tmp_path, recording: int) -> list[tuple[int, int]]:
    """The set aperture and shutter on C1 in M: at first, after a turn of the rear dial, and after a press and another turn."""
    fw, event = ready(img, M), 0x742B0000
    turn(fw, 1)
    turn(fw, C1)
    fw.poke(0x741214D8, bytes([1, 0]))  # a lens whose aperture the camera sets
    fw.poke(0x7412E8A1, recording, 1)
    out = [fw.peek(0x7412FAA0, 4)]
    for press in False, True:
        if press:
            fw.poke(event, struct.pack("<16I", 0, 0x1000, 0x1000, *[0] * 13))
            fw.call(0x40026767, a0=event)
        fw.poke(event, bytes(0x25) + b"\xff" + bytes(26))  # one step back
        fw.call(0x40026B10, a0=event)
        out.append(fw.peek(0x7412FAA0, 4))
    fw.run(tmp_path)
    return [(m.s16(0), m.s16(2)) for m in out]


@needs_stock
@needs_toolchain
def test_the_rear_dial_sets_it_also_while_recording(tmp_path):
    third = [(AV, TV), (AV, 0x756), (0x5AB, 0x756)]  # a third of a stop of shutter, then of aperture
    assert rear_dial(image(), tmp_path, 0) == rear_dial(changed("manual"), tmp_path, 0) == third
    assert rear_dial(image(), tmp_path, 1) == [(AV, TV)] * 3  # stock ignores it then
    assert rear_dial(changed("manual"), tmp_path, 1) == third


DRAW = 0x40077ACB, 0x40079DEE, 0x40079CD9, 0x40079EF0


def shown(img: bytes, tmp_path, cases: list[tuple[int, int]]) -> list[list[bool]]:
    """Whether the screen shows the aperture and the shutter (live view's two functions, then the other screen's), for each dial
    position and mode saved in C1."""
    fw, out = ready(img, M), []
    for at in *DRAW, 0x7BC4840B:
        fw.spy(at)
    fw.call(0x400A195B)  # sets the screen's pointers
    for dial, mode in cases:
        save_in_c1(fw, mode)
        turn(fw, 1)
        turn(fw, dial)
        fw.call(0x7BC4579C, a0=0x7413454C, a1=0x7412E7C0, d0=0x1400)  # gives the screen a copy of the state
        fw.poke(0x74134544 + 0x1339, 10, 1)
        for at in 0x4005A4CA, 0x4005A754, 0x4009111A, 0x4009140C:
            fw.calls()
            fw.call(at)
            out.append(fw.calls())
    fw.run(tmp_path)
    seen = [any(c.at in DRAW for c in calls) for calls in out]
    return [seen[i:i + 4] for i in range(0, len(seen), 4)]


@needs_stock
@needs_toolchain
def test_the_screen_shows_what_can_be_set(tmp_path):
    new, modes, dials = changed("manual"), (P, A, S, M), [(d, P) for d in (1, A, S, M, MOVIE_P, 4)]
    assert shown(new, tmp_path, [(C1, m) for m in modes]) == [[m in (A, M), m in (S, M)] * 2 for m in modes]
    assert shown(new, tmp_path, dials) == shown(image(), tmp_path, dials)
    for i, at in enumerate(gf1.MANUAL_SHOWN):  # each of the four edits is needed, for its own function
        assert shown(changed("manual", without=at), tmp_path, [(C1, M)]) == [[j != i for j in range(4)]]


@needs_stock
@needs_toolchain
def test_no_button_changes_the_mode_on_c1(tmp_path):
    """One of them switches Flicker Reduction on the Motion Picture position, which is another shooting mode. C1 now counts as a
    movie position too, but must keep M."""
    buttons = [struct.unpack_from("<4I", image(), 0x3656E0 + 16 * i) for i in range(18)]  # bit, when, more, function
    got = {}
    for dial in MOVIE_P, C1:
        fw = ready(changed("manual"), M)
        for bit, _, _, handler in buttons:
            turn(fw, 1)
            turn(fw, dial)
            fw.poke(0x742B0000, struct.pack("<16I", 0, bit, bit, *[0] * 13))
            fw.call(handler, a0=0x742B0000)
            got[dial, bit] = fw.peek(0x7412E7F4, 1), fw.peek(0x7412FA5B, 1)
        fw.run(tmp_path)
    assert {bit for (dial, bit), (mode, _) in got.items() if dial == MOVIE_P and mode.u8() != 0x47} == {0x80}
    assert {(mode.u8(), flag.u8()) for (dial, _), (mode, flag) in got.items() if dial == C1} == {(M, 1)}


# --- the simulator's runner --------------------------------------------------------------------

@needs_stock
@needs_toolchain
def test_a_stray_write_is_noticed(tmp_path):
    fw = Firmware(image())
    fw.poke(0x40123456, image()[0x123456] ^ 1, 1)
    with pytest.raises(AssertionError, match="0x40123456"):
        fw.run(tmp_path)
    assert not list(tmp_path.iterdir())
