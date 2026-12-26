"""Looks in the GF1's image, picked with the dial on the FILM MODE button's screen, and their names (docs/notes/gf1/16-card-looks.md).

The camera's side is lumixfw/card/: card.c, stubs.S and link.ld. Its bytes are kept in card/code.txt, so a build needs no
compiler; `uv run python -m lumixfw.cardlooks` makes them again, and a test compares. Layouts are those of card/card.h.

The files on the card:
- FILMFX.CFG, shared with the E-P2 and the XZ-1: gf1look.menu1=Portra400 and so on, the looks the dial offers. Without it: all of them.
- FILMFX.LKG, for looks of your own: each entry replaces a flashed look, as FILMFX.LKS does on the E-P2.
"""

import re
import struct
import subprocess
import tempfile
from dataclasses import dataclass
from functools import cache
from pathlib import Path

SOURCE = Path(__file__).with_name("card")
CODE = SOURCE / "code.txt"
MARK = 0x314B4C47
MODES = ("standard", "dynamic", "nature", "smooth", "nostalgic", "vibrant", "standard-bw", "dynamic-bw", "smooth-bw")  # by number
KEPT = 0x74003BA4, 44  # in the camera's own settings: what was picked
MOST, NAME = 40, 14
LOOKS_AT = 0x4E8000
STATE_AT, STATE_ROOM = 0x6A1300, 0x100  # run address 0x7BD91300
LOAD_AT = 0x199C
FLASH = 0x40000000
RAM = 0x7BC00000 - 0x510000
CFG, LKG = "FILMFX.CFG", "FILMFX.LKG"
CFG_LIMIT = 4096  # the file must be smaller
VERSION = "looks=1"
_ID = re.compile(r"[A-Za-z0-9_]+")
_LABEL = re.compile(r"[ -{}~]+")  # what the camera's font has, without the | that ends it
FONT, SIGN = 0x38E3BC, 0x0F1C  # glyphs by character: width first, 16 bits, big end first; the B&W sign
WIDEST = 167  # pixels: the widest film mode name Panasonic has, in another language
_HEAD, _DATA = struct.Struct("<I16s16s"), struct.Struct("<BB2B2h350s160s240s")
SIZE = 796


class CardError(ValueError):
    pass


def _need(ok: bool, what: str) -> None:
    if not ok:
        raise CardError(what)


@dataclass(frozen=True)
class CardLook:
    id: str
    label: str
    bw: bool
    curves: bytes  # five of 70 bytes, contrast -2 to +2
    colour: bytes = bytes(160)  # by contrast, tungsten then daylight: 8 words each
    hue: bytes = bytes(240)  # the same: 24 bytes each
    gain: tuple[int, int] = (128, 128)  # red, blue; 128 is 1
    level: tuple[int, int] = (0, 0)  # red, blue black level of photos
    sign: bool = False  # the B&W sign fits after the name

    def check(self) -> None:
        _need(bool(_ID.fullmatch(self.id)) and len(self.id) <= NAME and self.id != "Off",
              f"{self.id!r}: an id is at most {NAME} letters, digits and _, and not Off")
        _need(bool(_LABEL.fullmatch(self.label)) and len(self.label) <= NAME, f"{self.label!r}: a label is at most {NAME} plain characters, no |")
        _need((len(self.curves), len(self.colour), len(self.hue)) == (350, 160, 240), f"{self.id}: tables of the wrong size")
        _need(all(64 <= v <= 192 for v in self.gain) and all(-32 <= v <= 32 for v in self.level), f"{self.id}: gain or black level out of range")

    def data(self) -> bytes:
        return _DATA.pack(self.bw, self.sign, *self.gain, *self.level, self.curves, self.colour, self.hue)

    def pack(self) -> bytes:
        self.check()
        return (_HEAD.pack(MARK, self.id.encode(), self.label.encode()) + self.data()).ljust(SIZE, b"\0")


def _look(ident: str, label: str, data: bytes) -> CardLook:
    bw, sign, red, blue, low_red, low_blue, curves, colour, hue = _DATA.unpack(data)
    _need(bw <= 1 and sign <= 1, f"{ident}: not a look")
    look = CardLook(ident, label, bool(bw), curves, colour, hue, (red, blue), (low_red, low_blue), bool(sign))
    look.check()
    return look


def unpack(raw: bytes) -> CardLook:
    mark, ident, label = _HEAD.unpack_from(raw)
    _need(len(raw) == SIZE and mark == MARK, "not a look")
    look = _look(ident.rstrip(b"\0").decode("ascii"), label.rstrip(b"\0").decode("ascii"), raw[_HEAD.size:_HEAD.size + _DATA.size])
    _need(look.pack() == raw, f"{look.id}: not packed as it should be")
    return look


def width(image: bytes, text: str) -> int:
    """How wide the camera's large font draws this, in pixels."""
    def glyph(c: str) -> int:
        at = struct.unpack_from("<I", image, FONT + 4 * ord(c))[0] - FLASH
        return image[at] << 8 | image[at + 1]
    return sum(map(glyph, text))


def named(image: bytes, label: str, bw: bool) -> bool:
    """Whether the B&W sign goes after this name. Raises if the name alone is too wide."""
    _need(bool(_LABEL.fullmatch(label)) and len(label) <= NAME, f"{label!r}: a label is at most {NAME} plain characters, no |")
    _need(width(image, label) <= WIDEST, f"{label!r} is {width(image, label)} pixels wide on the GF1; {WIDEST} fit")
    return bw and width(image, label + chr(SIGN)) <= WIDEST


# --- the image ---------------------------------------------------------------------------------

def read_code(path: Path) -> tuple[tuple[int, bytes], ...]:
    """(image offset, bytes) from a file that `write_code` made."""
    out: list[tuple[int, bytes]] = []
    for line in path.read_text(encoding="ascii").splitlines():
        if line and line[0] != "#":
            at, new = int(line.split()[0], 16), bytes.fromhex(line.split()[1])
            if out and out[-1][0] + len(out[-1][1]) == at:  # a further row of the same piece
                out[-1] = out[-1][0], out[-1][1] + new
            else:
                out.append((at, new))
    return tuple(out)


@cache
def code() -> tuple[tuple[int, bytes], ...]:
    """(image offset, bytes) of the camera code: the changed places in Panasonic's, and our own."""
    return read_code(CODE)


def _state(first: dict[str, int], names: bool) -> bytes:
    return (bytes(first.get(m, 0) for m in MODES) + bytes(9) + bytes([names])).ljust(STATE_ROOM, b"\0")


def edits(looks: list[CardLook], first: dict[str, str] | None = None, load: bool = True, names: bool = True) -> list[tuple[int, bytes]]:
    """The edits that put these looks and the code in the image. `first` (film mode -> id): the looks until one is picked in the
    camera. load=False leaves the card alone: the dial then offers every look."""
    _need(0 < len(looks) <= MOST, f"1 to {MOST} looks, not {len(looks)}")
    ids = [x.id for x in looks]
    _need(len(set(ids)) == len(ids), "two looks have the same id")
    numbers = {}
    for mode, name in (first or {}).items():
        _need(mode in MODES and name in ids, f"{mode} = {name}: no such film mode or look")
        _need(looks[ids.index(name)].bw == mode.endswith("-bw"), f"{name} cannot go in {mode}: colour, or black and white")
        numbers[mode] = ids.index(name) + 1
    return [*((at, new) for at, new in code() if load or at != LOAD_AT),
            (LOOKS_AT, struct.pack("<2I", MARK, len(looks)) + b"".join(x.pack() for x in looks)), (STATE_AT, _state(numbers, names))]


def read(image: bytes) -> list[CardLook]:
    """The looks in a deframed image."""
    mark, count = struct.unpack_from("<2I", image, LOOKS_AT)
    _need(mark == MARK and 0 < count <= MOST, "no looks for the card in this image")
    return [unpack(image[LOOKS_AT + 8 + SIZE * i:][:SIZE]) for i in range(count)]


def known(given: list[tuple[int, bytes]]) -> list[tuple[int, bytes]]:
    """The edits among these that are what `edits` makes; none if anything in them is missing or differs."""
    mine = [at for at, _ in code()] + [LOOKS_AT, STATE_AT]
    ours = sorted(e for e in given if e[0] in mine)
    block = next((new for at, new in ours if at == LOOKS_AT), b"")
    state = next((new for at, new in ours if at == STATE_AT), b"")
    try:
        looks = read(bytes(LOOKS_AT) + block)
        slots = {m: looks[n - 1].id for m, n in zip(MODES, state) if n}
        want = edits(looks, slots, any(at == LOAD_AT for at, _ in ours), state[18] == 1)
    except (CardError, struct.error, IndexError, UnicodeDecodeError):
        return []
    return ours if ours == sorted(want) else []


# --- the files on the card ---------------------------------------------------------------------

def settings(menu: list[str], names: bool = True, template: str = "") -> str:
    """FILMFX.CFG: `template` with the GF1's lines set, for a dial that offers these looks (ids) in this order. Its other lines, those
    of the other cameras, stay."""
    _need(len(menu) <= MOST and len(set(menu)) == len(menu), f"at most {MOST} looks for the dial, each once")
    out = [line for line in template.splitlines() if not line.startswith("gf1look.")]
    if not out:
        out = ["Film looks: copy to the card root as " + CFG]
    out += [f"gf1look.menu{n}={ident}" for n, ident in enumerate(menu, 1)] + [f"gf1look.name={'on' if names else 'off'}"]
    text = "".join(line + "\r\n" for line in out)
    _need(text.isascii() and len(text) < CFG_LIMIT, f"{CFG} must be plain text under {CFG_LIMIT} bytes")
    return text


def _name_of(ident: str) -> int:
    total = 5381
    for v in ident.encode():
        total = (total * 33 + v) & 0xFFFFFFFF
    return total or 1


def kept(picks: dict[str, str]) -> bytes:
    """What the camera keeps for these picks (film mode -> id)."""
    look = [_name_of(picks[m]) if m in picks else 0 for m in MODES]
    total = MARK
    for v in look:
        total = (total * 33 + v) & 0xFFFFFFFF
    return struct.pack("<11I", MARK, *look, total)


def _sum(look: CardLook) -> int:
    total = 0
    for v in look.pack()[4:_HEAD.size + _DATA.size]:
        total = (total * 33 + v) & 0xFFFFFFFF
    return total


def replace(flashed: list[CardLook], entries: list[tuple[str, CardLook]]) -> list[CardLook]:
    """The looks the camera has with these entries (flashed id -> new look). Refuses what the camera would drop without a word."""
    ids, out, done = [x.id for x in flashed], list(flashed), set()
    for old, new in entries:
        _need(old in ids, f"{old}: not a look in the image")
        at = ids.index(old)
        _need(at not in done, f"{old}: replaced twice")
        new.check()
        _need(new.bw == flashed[at].bw, f"{new.id} cannot replace {old}: one is black and white, the other colour")
        _need(all(new.id not in (ids[k], out[k].id) for k in range(len(out)) if k != at), f"{new.id}: another look has this id")
        out[at] = new
        done.add(at)
    return out


def generate(flashed: list[CardLook], entries: list[tuple[str, CardLook]]) -> str:
    """FILMFX.LKG."""
    replace(flashed, entries)
    lines = [VERSION, "# GF1: replace|id|label|converted look|sum"]
    lines += [f"{old}|{x.id}|{x.label}|{x.data().hex()}|{_sum(x):08x}" for old, x in entries]
    return "".join(line + "\r\n" for line in lines)


# --- the code ----------------------------------------------------------------------------------

FLAGS = ("-Os -ffreestanding -mno-mult-bug -fno-common -fno-tree-loop-distribute-patterns -fno-unwind-tables "
         "-fno-asynchronous-unwind-tables -Wall -Wextra -Werror").split()


def build_code(tool, work: Path, source: Path) -> list[tuple[int, bytes]]:
    """(image offset, bytes) of the sources in a folder (*.c, *.S, link.ld). `tool`: name -> path of a toolchain program."""
    def run(*command) -> None:
        done = subprocess.run([str(c) for c in command], check=False, capture_output=True, text=True)
        _need(done.returncode == 0, f"{Path(command[0]).name}: {done.stderr}")
    objects, elf = [], work / "code.elf"
    for file in sorted(source.glob("*.S")) + sorted(source.glob("*.c")):
        objects.append(work / (file.stem + ".o"))
        run(*([tool("gcc"), *FLAGS, "-c"] if file.suffix == ".c" else [tool("as")]), "-o", objects[-1], file)
    run(tool("ld"), "-T", source / "link.ld", "-o", elf, *objects)
    raw, out = elf.read_bytes(), []
    at, size, count = struct.unpack_from("<I", raw, 32)[0], *struct.unpack_from("<2H", raw, 46)
    for i in range(count):  # the sections, as the segments bring the ELF header along
        _, kind, flags, run_at, offset, length = struct.unpack_from("<6I", raw, at + i * size)
        if kind == 1 and flags & 2 and length:
            out.append((run_at - (RAM if run_at >= 0x7BC00000 else FLASH), raw[offset:offset + length]))
    return sorted(out)


def compile_code(tool, work: Path) -> list[tuple[int, bytes]]:
    """The camera code from its source."""
    return build_code(tool, work, SOURCE)


def write_code(path: Path, title: str, make) -> None:
    """Compiles with `make` (compile_code) and keeps the bytes in a text file."""
    from olyfw import toolchain

    found = toolchain.find()
    _need(found is not None, "no mn10300-elf toolchain (on Windows run this in WSL)")
    with tempfile.TemporaryDirectory() as work:
        parts = make(found.tool, Path(work))
    text = f"# {title} Image offset, bytes.\n"
    for at, new in parts:
        text += "".join(f"{at + i:#08x} {new[i:i + 60].hex()}\n" for i in range(0, len(new), 60))
    path.write_text(text, encoding="ascii", newline="\n")
    print(f"{path}: {sum(len(new) for _, new in parts)} bytes in {len(parts)} places")


def main() -> None:
    write_code(CODE, "The GF1's card code, from card.c, stubs.S and link.ld: `uv run python -m lumixfw.cardlooks`.", compile_code)


if __name__ == "__main__":
    main()
