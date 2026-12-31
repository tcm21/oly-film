"""gf1fw: patch bytes in the Panasonic Lumix GF1 1.22 update file.

    uv run gf1fw patch --stock GF1__122.bin --edit 0x7FA00E=1234 [--edit OFFSET=@file] [--build 0x31] [--out FILE]
    uv run gf1fw patch --stock GF1__122.bin --bw-tint sepia|monochrome|RED,BLUE [--out FILE]
    uv run gf1fw patch --stock GF1__122.bin --manual-movies --min-shutter --iso-max --flash-power --open-gate 960x720 [--out FILE]
    uv run gf1fw tables
    uv run gf1fw check FILE [--camera STOCK_OR_PATCHED_FILE]
    uv run gf1fw deframe FILE OUT

`patch` changes the film mode tables, the black and white tint and Nostalgic's white balance, and nine things that
need a change of code, with their exact bytes only (`gains`, `levels`, `exposure`, `manual_movies`, `open_gate`,
`cardlooks.edits`, `minshutter.edits`, `isomax.edits` and `flashpower.merge`).
Offsets are in the deframed image (as in docs/notes/gf1 and Ghidra: file 0 runs at 0x40000000). The format is
unrelated to the Olympus one, so this shares nothing with the rest of olyfw.

The file is 34-byte frames: 32 data bytes and a big-endian u16 that brings the frame's word sum to zero.
The last frame's data brings each of the 16 word columns of the whole image to zero, as in Panasonic's file
(the camera only sums 8 columns, words k and k + 8 together, so this is the stricter rule). Before either check
the camera compares the header at 0x6A0 with its own (`gate`). Evidence: docs/notes/gf1/README.md.
"""

import argparse
import hashlib
import struct
import sys
from array import array
from functools import lru_cache
from pathlib import Path

from . import cardlooks, flashpower, isomax, minshutter

STOCK_SHA256 = "c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3"
DATA, FRAME = 32, 34
BODY = 0x800000  # then the 32-byte trailer

HEADER = 0x6A0
VERSION, BUILD, MODEL, WORD_AC, FLOOR = 0x6A0, 0x6A2, 0x6AA, 0x6AC, 0x6B2
STOCK_BUILD = 0x30
# Build word of a patched image: above the stock camera's floor (0x30). Its own floor goes below the stock
# build, or the patched camera would refuse the stock file and there would be no way back.
PATCHED_BUILD, PATCHED_FLOOR = 0x31, 0x2F


# The tint of the three black and white film modes: two 16-bit words that FUN_7bc78bc3 copies to the colour hardware,
# stock (0, 0). Beside it are the pairs of the My Color settings Sepia and Monochrome. Each is read as a signed byte,
# red then blue, because Sepia's words are 0x13 and 0xF0. One step is 1 of 255 in
# the JPEG's Cr and Cb, the same from black to white (photos in My Color Monochrome, Dec 25). Values past the stock ones are untested.
BW_TINT = 0x7F94AC
TINT_MAX = 32
TINTS = {"sepia": (19, -16), "monochrome": (6, -16)}

# Nostalgic's own warmth: with auto white balance, FUN_7bc7c50f multiplies the red and then the blue gain by these two bytes
# and divides by 100 when the film mode is 4. Stock 108, 90. No other film mode has such a pair (docs/notes/gf1/12-warmth.md).
NOSTALGIC_WB = 0x7F96F8

# A red and a blue gain for each film mode, with every white balance setting: a change of code, in place of 200 bytes
# of FUN_7bc79f4e (gains.S). After the code comes a table, then NOPs. On a camera since Dec 24 (GF1 test 7).
GAINS_AT, GAINS_ROOM = 0x589F75, 200
GAINS_CODE = bytes.fromhex(
    "fca29c742874f86608f8960cf8660af8960da001c924f8460da500c81da506c5193f230da503c70629fd23fff04310dd8bff"
    "ffff8004f0533c2010f1d03d2112f1d53c200c3d210ddd99000000b00cf8b80cfc823b5e2774f8b80dfc823c5e2774f8421e"
    "a008c562e0fcdc06a0c77bf160f044f8bc10f244f8c407f89310f84401f8bc12f244f8c407f89312dc3c000000")
GAIN_ONE, GAIN_LOW, GAIN_HIGH = 128, 64, 192
NOP = b"\xcb"

# A red and a blue black level for each film mode, for photos: a jump in FUN_7bca8912, and what it jumps to, in a test routine
# that is switched off (levels.S). After the code comes a table of signed offsets, then NOPs. One step up takes 1/4 of a
# 12-bit RAW step off its channel (GF1 test 8). The camera's own level is 0x200, and black in the RAW files is 16.
LEVELS_HOOK_AT, LEVELS_HOOK = 0x5B892E, bytes.fromhex("dcb40b0000") + NOP * 7
LEVELS_AT, LEVELS_ROOM = 0x5B94DD, 217
LEVELS_CODE = bytes.fromhex(
    "dcd9000000f89304f89306f89308f8930aa000c82cfca9c86b2774a544c822fca94e6e2774a508c51855fcdc2295ca7bf164f064e1"
    "f89708f86402e1f89706dc1ef4ffffcb")
LEVEL_MOST = 32

# Panasonic's auto exposure aims 1/3 stop higher in Vibrant, 1/3 lower in Smooth and 2/3 higher in Smooth B&W, which a look there
# does not want. FUN_7bc56c78 tests for each of the three with a `cmp` and a `beq`: without the `beq` the mode goes the way of
# Standard. Scene modes and My Color have their own branches (docs/notes/gf1/14-cross-check.md). Not on a camera yet.
EXPOSURE_AT = {"vibrant": 0x566DDF, "smooth": 0x566DE3, "smooth-bw": 0x566DE7}
FILM_MODES = ("standard", "dynamic", "nature", "smooth", "nostalgic", "vibrant", "standard-bw", "dynamic-bw", "smooth-bw")

# Manual exposure in movies, with the mode dial on C1. The GH1's movie P, A, S and M are still in the code, behind a flag that each
# custom set has and the GF1 never sets. C1's now reads as 1 (FUN_4001694f), also right after the set is loaded (FUN_4002ff0a), and
# the four places that show aperture and shutter go by the shooting mode, not by a setting the GF1 leaves at P. On a camera since
# Dec 25 (GF1 test 14, docs/notes/gf1/15-video.md).
MANUAL_FLAG, MANUAL_KEEP, MANUAL_SHOWN = 0x01697B, 0x02FF77, (0x05A542, 0x05A7CE, 0x091151, 0x091444)

# Open gate: Motion JPEG VGA takes the sensor drive that reads every third line of the 4:3 frame instead of every fifth, and the
# recorder keeps it at one of these sizes (whole blocks of 16, and 4:3). On a camera since Dec 25, 960x720 without
# GATE_PART (GF1 test 14) and 1216x912 with it (GF1 test 15). Both have black rows at the bottom, from
# sensor line 992 on, most likely the sensor's own limit in this drive. The author dropped open gate for that (Dec 25); it stays here as
# an experimental option, off in looks/gf1.toml. GATE_PART only takes the last lines away, up to 1031; the camera puts the smaller window in the middle. No stock movie uses
# this entry. Leave the two line numbers in FUN_400c9f8b alone (end of the frame, valid lines): moving them did not help and spoiled the
# black level (GF1 tests 16 and 17, docs/notes/gf1/15-video.md, step 5).
OPEN_GATE = ("960x720", "1216x912", "1344x1008")
GATE_PART, SENSOR_PART = 0x49F958, (36, 26, 1264, 948)  # of the fine drive in 4:3: left, top, width, height
GATE_DRIVE, GATE_WINDOW = 0x0B1794, 0x55B3D3  # jumps in FUN_400b175e and FUN_7bc4b3a6
GATE_WIDTH, GATE_HEIGHT = 0x151012, 0x15101B  # in FUN_40150f67
GATE_BUFFER, GATE_LINE, GATE_ROOM = 0x1523B3, 0x1523B8, 0x1523C4  # in FUN_4015234d
GATE_STEPS = 0x4C8AB0  # VGA's four quality steps: with less buffer left than this, KB a frame at most, compression table
HD_STEPS = ((0, 128, 133), (8, 110, 146), (6, 100, 150), (4, 92, 155))  # the same of stock Motion JPEG HD, 1280 x 720

# Standard's gains and cross terms: the usual ten tables, and the pair some cameras use instead in P, A, S and M, at
# every contrast level (FUN_7bc7d896; docs/notes/gf1/README.md). Curves and the 24-byte tables have no second set, but
# those cameras then take the 24-byte pair of the middle contrast level at every level.
STANDARD_COLOUR = (0x7FA200, 0x7FA2A0)
STANDARD_PASM = (0x7F72E0, 0x7F7300)
STANDARD_SECTORS = [0x7FA2C0 + i * 32 for i in range(10)]  # by contrast level, tungsten then daylight


def _film_tables() -> list[tuple[int, int, str]]:
    """The tables the film mode code points at (FUN_7bc86360, FUN_7bc871d6): (start, end, what), end not included."""
    out = []

    def run(at: int, count: int, size: int, step: int, what: str) -> int:
        out.extend((at + i * step, at + i * step + size, what) for i in range(count))
        return at + count * step
    # Read straight from flash, back to back: curves of mode 1, then both kinds of colour table of modes 1, 5 and 4.
    at = run(0x4A3640, 5, 70, 70, "tone curve")
    for _ in range(3):
        at = run(run(at, 10, 16, 16, "colour"), 10, 24, 24, "colour")
    # Copied to RAM at boot (FUN_400c6f5c), with unused bytes between some of them.
    for at in 0x7F9C00, 0x7F9E00, 0x7FA000, 0x7FA400, 0x7FA800:
        run(at, 7, 70, 70, "tone curve")
    for at in 0x7FA200, 0x7FA600, 0x7FAA00:
        run(at, 10, 16, 16, "colour")
        run(at + 0xC0, 10, 24, 32, "colour")
    run(STANDARD_PASM[0], 2, 16, 16, "colour, Standard in P/A/S/M on some cameras")
    out.append((BW_TINT, BW_TINT + 4, "black and white tint"))
    out.append((NOSTALGIC_WB, NOSTALGIC_WB + 2, "Nostalgic's red and blue gains, per cent, auto white balance"))
    return sorted(out)


# The only places `patch` may change besides the header. Near them are values the camera needs to start, and the key
# thresholds the recovery keys depend on (0x7FB5CE); elsewhere are code, settings and what the updater keeps or skips.
FILM_TABLES = _film_tables()


class Gf1Error(Exception):
    pass


def _words(data: bytes) -> array:
    w = array("H", data)
    if sys.byteorder == "little":
        w.byteswap()
    return w


def deframe(raw: bytes) -> bytes:
    """The data of every frame, trailer included; raises if a check fails."""
    if problems := verify(raw):
        raise Gf1Error("; ".join(problems))
    return b"".join(raw[i:i + DATA] for i in range(0, len(raw), FRAME))


def trailer(body: bytes) -> bytes:
    w = _words(body)
    return struct.pack(">16H", *(-sum(w[c::16]) & 0xFFFF for c in range(16)))


def frame(body: bytes) -> bytes:
    """The update file for an image body (without trailer)."""
    if len(body) % DATA:
        raise Gf1Error(f"{len(body):#x} bytes is not a whole number of frames")
    data = body + trailer(body)
    w = _words(data)
    checks = array("H", [-v & 0xFFFF for v in map(sum, zip(*[iter(w)] * 16))])
    out = array("H", bytes(len(data) // DATA * FRAME))
    for c in range(16):
        out[c::17] = w[c::16]
    out[16::17] = checks
    if sys.byteorder == "little":
        out.byteswap()
    return out.tobytes()


def verify(raw: bytes) -> list[str]:
    """Faults in the frame checks and the 16 column sums; empty if none. Whatever passes here passes the
    camera's own checks (FUN_400c82c8, FUN_400c8695, FUN_400c86be), which sum 8 columns."""
    if not raw or len(raw) % FRAME:
        return [f"{len(raw)} bytes is not a whole number of {FRAME}-byte frames"]
    w = _words(raw)
    problems = []
    bad = [i for i, v in enumerate(map(sum, zip(*[iter(w)] * 17))) if v & 0xFFFF]
    if bad:
        problems.append(f"{len(bad)} bad frame check(s), first in frame {bad[0]}")
    cols = [c for c in range(16) if sum(w[c::17]) & 0xFFFF]
    if cols:
        problems.append(f"the column sums are not zero (columns {cols})")
    return problems


def header(data: bytes) -> dict[str, int]:
    def u16(at: int) -> int:
        return struct.unpack_from("<H", data, at)[0]
    return {"version": u16(VERSION), "build": u16(BUILD), "model": u16(MODEL),
            "word_ac": struct.unpack_from("<I", data, WORD_AC)[0], "floor": u16(FLOOR)}


def gate(card: bytes, camera: bytes) -> int:
    """The result code of the camera's header check (FUN_400bbd2b) for a card image, both deframed."""
    new, own = header(card), header(camera)
    if new["build"] <= own["floor"]:
        return 0xE0
    if new["model"] != own["model"]:
        return 0xD0
    if new["build"] != own["build"]:
        return 0x31  # 0x11 | 0x20
    return 0x33 if new["word_ac"] != own["word_ac"] else 0x10


def accepts(code: int) -> bool:
    """Whether the update screen goes on to offer the file (0x4004AA92)."""
    return code & 0x30 == 0x30 and code & 3 != 0


def _outside_tables(at: int, end: int) -> int | None:
    """The first byte from `at` to `end` that no film table holds. An edit may cover tables that touch."""
    for s, e, _ in FILM_TABLES:
        if s <= at < e:
            at = e
        if at >= end:
            return None
    return at


def gains(by_mode: dict[str, tuple[int, int]]) -> tuple[int, bytes]:
    """The edit that gives film modes these red and blue gains, per mille to add; the others keep Panasonic's."""
    if wrong := set(by_mode) - set(FILM_MODES):
        raise Gf1Error(f"no film mode {', '.join(sorted(wrong))}")
    table = [round(GAIN_ONE * (1 + v / 1000)) for m in FILM_MODES for v in by_mode.get(m, (0, 0))]
    if not all(GAIN_LOW <= v <= GAIN_HIGH for v in table):
        raise Gf1Error("a red or blue gain is out of range (half to one and a half)")
    return GAINS_AT, (GAINS_CODE + bytes(table)).ljust(GAINS_ROOM, NOP)


def _is_gains(at: int, new: bytes) -> bool:
    """Whether an edit is what `gains` makes: this code and nothing else, with a sane table."""
    n = len(GAINS_CODE)
    table = new[n:n + 2 * len(FILM_MODES)]
    return (at == GAINS_AT and new == (GAINS_CODE + table).ljust(GAINS_ROOM, NOP) and len(new) == GAINS_ROOM
            and all(GAIN_LOW <= v <= GAIN_HIGH for v in table))


def exposure(modes) -> list[tuple[int, bytes]]:
    """The edits that take Panasonic's own exposure shift out of these film modes; those without one need none."""
    return [(at, NOP * 2) for mode, at in EXPOSURE_AT.items() if mode in modes]


def levels(by_mode: dict[str, tuple[int, int]]) -> list[tuple[int, bytes]]:
    """The two edits that move film modes' red and blue black level in photos by these steps; the others keep Panasonic's."""
    if wrong := set(by_mode) - set(FILM_MODES):
        raise Gf1Error(f"no film mode {', '.join(sorted(wrong))}")
    table = [v for m in FILM_MODES for v in by_mode.get(m, (0, 0))]
    if not all(-LEVEL_MOST <= v <= LEVEL_MOST for v in table):
        raise Gf1Error(f"a black level is out of range (-{LEVEL_MOST} to {LEVEL_MOST})")
    return [(LEVELS_HOOK_AT, LEVELS_HOOK), (LEVELS_AT, (LEVELS_CODE + struct.pack("<18h", *table)).ljust(LEVELS_ROOM, NOP))]


def _is_levels(edits: list[tuple[int, bytes]]) -> list[tuple[int, bytes]]:
    """The edits among these that are what `levels` makes; none if one of the two is missing or anything in them differs."""
    pair = [e for e in edits if e[0] in (LEVELS_HOOK_AT, LEVELS_AT)]
    code = next((new for at, new in pair if at == LEVELS_AT), b"")
    n = len(LEVELS_CODE)
    if len(pair) != 2 or len(code) != LEVELS_ROOM:
        return []
    table = struct.unpack_from("<18h", code, n)
    by_mode = {m: table[2 * i:2 * i + 2] for i, m in enumerate(FILM_MODES)}
    if any(abs(v) > LEVEL_MOST for v in table) or sorted(pair) != levels(by_mode):
        return []
    return pair


def manual_movies() -> list[tuple[int, bytes]]:
    """The edits that make movies keep the set exposure with the dial on C1: both values with M saved there, one with A or S."""
    return [(MANUAL_FLAG, bytes.fromhex("8501") + NOP * 4), (MANUAL_KEEP, NOP * 6),
            *((at, bytes.fromhex("fad00200")) for at in MANUAL_SHOWN)]


def movie_buffer(width: int, height: int) -> tuple[int, int]:
    """Line length and bytes of one of the movie recorder's picture buffers, by the rule that gives all the stock ones."""
    line = ((width + 128) // 32 + 1) * 32
    return line, line * (height + 24) * 3 // 2


def open_gate(size: str) -> list[tuple[int, bytes]]:
    """The edits that make Motion JPEG VGA record the 4:3 frame (95 % of its width and height) at this size, with as many bytes a
    pixel as stock HD."""
    if size not in OPEN_GATE:
        raise Gf1Error(f"no open gate size {size}: want {', '.join(OPEN_GATE)}")
    width, height = map(int, size.split("x"))
    line, buffer = movie_buffer(width, height)
    steps = [(left, round(kb * width * height / (1280 * 720)), table) for left, kb, table in HD_STEPS]
    # The encoder may fill twice the first step's KB, and the first frame goes here: stock's 256 KB, or as much as that takes.
    room = max(0x40000, -(-2 * steps[0][1] * 1024 // 0x20000) * 0x20000)
    return [(GATE_DRIVE, b"\x17"), (GATE_WIDTH, struct.pack("<H", width)), (GATE_HEIGHT, struct.pack("<H", height)),
            (GATE_BUFFER, struct.pack("<I", buffer)), (GATE_LINE, struct.pack("<H", line)), (GATE_ROOM, struct.pack("<I", room)),
            (GATE_PART, struct.pack("<4I", *SENSOR_PART)), (GATE_STEPS, b"".join(struct.pack("<IHH", *step) for step in steps)),
            (GATE_WINDOW, b"\x10")]


def _is_movie(edits: list[tuple[int, bytes]]) -> list[tuple[int, bytes]]:
    """The edits among these that are what `manual_movies` or `open_gate` makes, if none of theirs is missing."""
    return [e for change in (manual_movies(), *map(open_gate, OPEN_GATE)) if set(change) <= set(edits) for e in change]


@lru_cache(1)
def _stock_body(stock: bytes) -> bytes:
    """The stock file's data without the trailer, checked once: every `patch` starts from the same file."""
    if hashlib.sha256(stock).hexdigest() != STOCK_SHA256:
        raise Gf1Error("not the stock GF1 1.22 update file")
    return deframe(stock)[:BODY]


def patch(stock: bytes, edits: list[tuple[int, bytes]], build: int | None = PATCHED_BUILD) -> bytes:
    """The stock update file with `edits` (offset, bytes) made. build=None leaves the header stock: a 1.22
    camera is then expected to refuse the file."""
    original = _stock_body(stock)
    body = bytearray(original)
    done: list[tuple[int, int]] = []
    flash, others = flashpower.split(edits)
    shutter, others = minshutter.split(others)
    code = _is_levels(edits) + exposure(EXPOSURE_AT) + _is_movie(edits) + flash + shutter
    if set(isomax.edits()) <= set(edits):  # whole or not at all
        code += isomax.edits()
    if card := cardlooks.known(others):  # takes the place of the three changes of code above, and leaves the tables stock
        if any(at in (GAINS_AT, LEVELS_AT, *EXPOSURE_AT.values()) or at != BW_TINT and _outside_tables(at, at + len(new)) is None
               for at, new in edits if new):
            raise Gf1Error("looks for the card go in Panasonic's own image: no film mode tables, gains, black levels or exposure beside them")
        code += card
    for at, new in edits:
        end = at + len(new)
        if not new or at < 0 or end > BODY:
            raise Gf1Error(f"edit at {at:#x}, {len(new)} bytes: empty or outside the image (0 to {BODY:#x})")
        if at < HEADER + DATA and end > HEADER:
            raise Gf1Error(f"edit at {at:#x} touches the update header; use the build option")
        if not _is_gains(at, new) and (at, new) not in code and (stray := _outside_tables(at, end)) is not None:
            raise Gf1Error(f"edit at {at:#x}, {len(new)} bytes: {stray:#x} is not in a film mode table "
                           "('gf1fw tables' lists them)")
        if any(at < e and end > s for s, e in done):
            raise Gf1Error(f"edit at {at:#x} overlaps another edit")
        done.append((at, end))
        body[at:end] = new
    if build is not None:
        if not STOCK_BUILD < build <= 0xFFFF:
            raise Gf1Error(f"build {build:#x}: must be above the stock build {STOCK_BUILD:#x}")
        struct.pack_into("<H", body, BUILD, build)
        struct.pack_into("<H", body, FLOOR, PATCHED_FLOOR)
        if not accepts(gate(body, original)) or not accepts(gate(original, body)):
            raise Gf1Error("the header check would refuse this image, or the way back to stock")
    out = frame(bytes(body))
    if problems := verify(out):
        raise Gf1Error("; ".join(problems))
    return out


def _edit(text: str) -> tuple[int, bytes]:
    at, sep, value = text.partition("=")
    try:
        if not sep:
            raise ValueError("no '='")
        return int(at, 0), Path(value[1:]).read_bytes() if value.startswith("@") else bytes.fromhex(value)
    except (ValueError, OSError) as e:
        raise argparse.ArgumentTypeError(f"{text!r}: want OFFSET=HEX or OFFSET=@FILE ({e})")


def _mode_levels(text: str) -> tuple[str, tuple[int, int]]:
    mode, _, values = text.partition("=")
    try:
        red, blue = (int(v) for v in values.split(","))
        levels({mode: (red, blue)})
    except (ValueError, Gf1Error) as e:
        raise argparse.ArgumentTypeError(f"{text!r}: want MODE=RED,BLUE ({e})") from None
    return mode, (red, blue)


def tint(text: str) -> tuple[int, bytes]:
    """The edit for a black and white tint: a name in TINTS, or RED,BLUE."""
    try:
        red, blue = TINTS.get(text.lower()) or (int(v) for v in text.split(","))
    except ValueError:
        raise argparse.ArgumentTypeError(f"{text!r}: want {', '.join(TINTS)} or RED,BLUE such as 8,-6") from None
    if max(abs(red), abs(blue)) > TINT_MAX:
        raise argparse.ArgumentTypeError(f"{text!r}: each must be -{TINT_MAX} to {TINT_MAX}")
    return BW_TINT, struct.pack("<2H", red & 0xFF, blue & 0xFF)


def warnings(edits: list[tuple[int, bytes]]) -> list[str]:
    """What to know about these edits: a change of code, and Standard's colour tables, where some cameras read others in P, A, S, M."""
    def touched(area: tuple[int, int]) -> bool:
        return any(at < area[1] and at + len(new) > area[0] for at, new in edits)
    out = []
    for light, tables in ("tungsten", STANDARD_SECTORS[::2]), ("daylight", STANDARD_SECTORS[1::2]):
        middle = tables[2]
        if any(touched((t, t + 24)) for t in tables if t != middle) and not touched((middle, middle + 24)):
            out.append(f"Standard's 24-byte {light} tables are edited, but not the middle contrast level's at {middle:#x}: on "
                       "some cameras P, A, S and M use only that one and will not show the edit")
    if any(at == GAINS_AT for at, _ in edits):
        out.append("this file changes code (the red and blue gain of each film mode), not only tables")
    if any(at == LEVELS_AT for at, _ in edits):
        out.append("this file changes code (the red and blue black level of each film mode, in photos and their RAW files)")
    if shifted := [mode for mode, at in EXPOSURE_AT.items() if any(at == a for a, _ in edits)]:
        out.append(f"this file changes code (no exposure shift of its own in {', '.join(shifted)})")
    if any(at == MANUAL_FLAG for at, _ in edits):
        out.append("this file changes code (movies keep the set exposure with the dial on C1)")
    if any(at == cardlooks.LOOKS_AT for at, _ in edits):
        out.append("this file changes code (looks and their names, " + (f"picked with the dial; {cardlooks.CFG} on the card is read at switch-on)" if any(
            at == cardlooks.LOAD_AT for at, _ in edits) else "picked with the dial; the card is not read)"))
    if any(at == minshutter.OURS_AT for at, _ in edits):
        out.append("this file changes code (MIN. SHTR SPEED in the REC menu: the slowest shutter speed ISO AUTO takes before it raises the ISO)")
    if any(at == isomax.OURS_AT for at, _ in edits):
        out.append("this file changes code (ISO LIMIT SET at OFF: ISO AUTO goes up to 3200 in P, A and S, not 400)")
    if any(at == flashpower.OURS_AT for at, _ in edits):
        out.append("this file changes code (FORCED FLASH ON in the quick menu: the rear dial sets the flash's power, full to 1/32)")
    if any(at == GATE_DRIVE for at, _ in edits):
        out.append("this file changes code (Motion JPEG VGA records the 4:3 frame, larger); the last rows of these clips are black "
                   "(docs/notes/gf1/15-video.md), and the camera will not play them")
    usual, pasm = touched(STANDARD_COLOUR), touched(STANDARD_PASM)
    if usual and not pasm:
        out.append(f"Standard's colour is edited, but not its second set at {STANDARD_PASM[0]:#x}: on some cameras P, A, S and M "
                   "will not show the edit")
    if pasm and not usual:
        out.append("only Standard's second colour set is edited: the other shooting modes, and some cameras, will not show it "
                   f"(usual set at {STANDARD_COLOUR[0]:#x})")
    return out


def parse_edits(text: str) -> list[tuple[int, bytes]]:
    lines = [line.split("#")[0].strip() for line in text.splitlines()]
    return [_edit(line) for line in lines if line]


def read_edits(path: Path) -> list[tuple[int, bytes]]:
    """OFFSET=HEX a line; '#' starts a comment. `looklab gf1` writes these."""
    try:
        return parse_edits(path.read_text(encoding="utf-8"))
    except (ValueError, argparse.ArgumentTypeError) as e:
        raise Gf1Error(f"{path.name}: {e}") from e


def _report(name: str, card: bytes, camera: bytes) -> str:
    code = gate(card, camera)
    return f"header check, {name}: {code:#04x}, " + ("accepted" if accepts(code) else "refused")


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(prog="gf1fw", description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("patch", help="make edits in the stock update file")
    p.add_argument("--stock", type=Path, required=True, help="GF1__122.bin")
    p.add_argument("--edit", type=_edit, action="append", default=[], metavar="OFFSET=HEX|@FILE",
                   help="bytes to write in a film mode table, at an offset of the deframed image; repeatable")
    p.add_argument("--edits", type=Path, metavar="FILE", help="a text file of OFFSET=HEX lines, such as `looklab gf1` writes")
    p.add_argument("--bw-tint", type=tint, metavar="TINT", help="tint of the black and white film modes: sepia, monochrome "
                   "(the My Color settings' own), or RED,BLUE; write a negative first number as --bw-tint=-4,6")
    p.add_argument("--levels", type=_mode_levels, action="append", default=[], metavar="MODE=RED,BLUE",
                   help="move a film mode's red and blue black level in photos (a change of code; one up darkens by 1/4 RAW step), "
                   "such as nature=16,-8; repeatable")
    p.add_argument("--manual-movies", action="store_true", help="movies keep the set exposure with the mode dial on C1: aperture "
                   "and shutter if M is saved there, one of them with A or S (a change of code)")
    p.add_argument("--min-shutter", action="store_true", help="MIN. SHTR SPEED in the REC menu, for ISO AUTO in P and A (a change of code)")
    p.add_argument("--iso-max", action="store_true", help="ISO LIMIT SET at OFF lets ISO AUTO go up to 3200 in P, A and S (a change of code)")
    p.add_argument("--flash-power", action="store_true", help="on FORCED FLASH ON in the quick menu the rear dial sets the flash's power (a change of code)")
    p.add_argument("--open-gate", choices=OPEN_GATE, metavar="SIZE", help="experimental: Motion JPEG VGA records the 4:3 frame at this size: "
                   f"{', '.join(OPEN_GATE)} (a change of code)")
    g = p.add_mutually_exclusive_group()
    g.add_argument("--build", type=lambda s: int(s, 0), default=PATCHED_BUILD,
                   help=f"build word (default {PATCHED_BUILD:#x}); must differ from the image already on the camera")
    g.add_argument("--stock-header", action="store_true",
                   help="leave the header alone (a 1.22 camera should refuse the file)")
    p.add_argument("--out", type=Path, default=Path("out/gf1/GF1__122.bin"))
    sub.add_parser("tables", help="list the film mode tables that can be edited")
    c = sub.add_parser("check", help="run the camera's checks on an update file")
    c.add_argument("image", type=Path)
    c.add_argument("--camera", type=Path, help="update file of the firmware on the camera, for the header check")
    d = sub.add_parser("deframe", help="strip the framing")
    d.add_argument("image", type=Path)
    d.add_argument("out", type=Path)
    a = ap.parse_args(argv)
    if a.cmd == "tables":
        for start, end, what in FILM_TABLES:
            print(f"{start:#08x} {end - start:3d} bytes  {what}")
        return
    try:
        source = a.stock if a.cmd == "patch" else a.image
        if a.cmd != "check" and a.out.exists() and a.out.samefile(source):
            raise Gf1Error(f"{a.out} is the input file, not overwritten")
        raw = source.read_bytes()
        if a.cmd == "deframe":
            a.out.write_bytes(deframe(raw))
            return
        if a.cmd == "check":
            data = deframe(raw)
            print(f"checksums ok, {len(data) // DATA} frames")
            print("header " + ", ".join(f"{k} {v:#x}" for k, v in header(data).items()))
            if a.camera:
                print(_report(f"on a camera with {a.camera.name}", data, deframe(a.camera.read_bytes())))
            return
        if a.edits:
            a.edit += read_edits(a.edits)
        if a.bw_tint:
            a.edit.append(a.bw_tint)
        if a.levels:
            a.edit += levels(dict(a.levels))
        if a.manual_movies:
            a.edit += manual_movies()
        if a.open_gate:
            a.edit += open_gate(a.open_gate)
        if a.min_shutter:
            a.edit = minshutter.merge(a.edit)
        if a.iso_max:
            a.edit += isomax.edits()
        if a.flash_power:
            a.edit = flashpower.merge(a.edit)
        out = patch(raw, a.edit, None if a.stock_header else a.build)
        old, new = deframe(raw), deframe(out)
        for at, b in sorted(a.edit):
            print(f"{at:#08x} {len(b)} bytes: {old[at:at + len(b)][:16].hex()} -> {b[:16].hex()}"
                  + (" ..." if len(b) > 16 else ""))
        for text in warnings(a.edit):
            print("note: " + text)
        before, after = header(old), header(new)
        print("header: " + (", ".join(f"{k} {before[k]:#x} -> {after[k]:#x}" for k in before if before[k] != after[k])
                            or "stock"))
        print(_report("stock camera, this file", new, old))
        print(_report("camera with this file, stock file", old, new))
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_bytes(out)
        print(f"{a.out}  sha256 {hashlib.sha256(out).hexdigest()}")
        print("NOT TESTED ON ANY CAMERA. Before flashing, save the camera's flash (gf1usb) and put a checked GF1.AHX on a "
              "second card (gf1ahx). That helps only while the camera still starts, not after a flash that stopped halfway.")
    except (Gf1Error, OSError) as e:
        raise SystemExit(str(e))


if __name__ == "__main__":
    main()
