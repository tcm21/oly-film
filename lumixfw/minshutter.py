"""A minimum shutter speed for ISO AUTO on the GF1, set in Panasonic's own menu row MIN. SHTR SPEED, which the camera has switched
off (docs/notes/gf1/20-min-shutter.md).

The camera's side is lumixfw/shutter/. Its bytes are kept in shutter/code.txt, so a build needs no compiler;
`uv run python -m lumixfw.minshutter` makes them again, and a test compares. Goes with the looks of `cardlooks` or without: both
take over the function that gives the screen its texts, so with both in the image this code comes first and hands on to theirs.
"""

import struct
from functools import cache
from pathlib import Path

from .cardlooks import build_code, known, read_code, write_code

SOURCE = Path(__file__).with_name("shutter")
CODE = SOURCE / "code.txt"
KEPT = 0x74003CA8  # one byte of the camera's own settings
SPEEDS = {3: 60, 4: 80, 5: 100, 6: 125, 7: 160, 8: 200, 9: 250, 10: 500}  # what it holds; anything else is OFF
TEXT_AT, OURS_AT = 0x07DB98, 0x50F000
JUMP = b"\xdc"  # and the distance, 32 bits
OTHER = 11  # bytes at the end of our code: every other text


def _jump(at: int, to: int) -> bytes:
    return JUMP + struct.pack("<i", to - at)


@cache
def code() -> tuple[tuple[int, bytes], ...]:
    """(image offset, bytes) of the change in Panasonic's own image."""
    return read_code(CODE)


def edits(others: list[tuple[int, bytes]] = ()) -> list[tuple[int, bytes]]:
    """The edits for the menu row. `others`: those of `cardlooks`, if they go in the same image. Leave out theirs at TEXT_AT."""
    theirs = next((new for at, new in others if at == TEXT_AT), None)
    if theirs is None:
        return list(code())
    target = TEXT_AT + struct.unpack("<i", theirs[1:])[0]
    out = []
    for at, new in code():
        if at == OURS_AT:
            here = at + len(new) - OTHER
            new = new[:-OTHER] + _jump(here, target).ljust(OTHER, b"\xcb")
        out.append((at, new))
    return out


def merge(others: list[tuple[int, bytes]]) -> list[tuple[int, bytes]]:
    """`others` and the menu row in one list."""
    return [e for e in others if e[0] != TEXT_AT] + edits(others)


def split(given: list[tuple[int, bytes]]) -> tuple[list[tuple[int, bytes]], list[tuple[int, bytes]]]:
    """(ours, the others as they were before `merge`). Ours is empty, and the others all, if anything of ours is missing or differs, or
    if it hands on to looks that are not there."""
    mine = {at for at, _ in code()}
    ours, others = [e for e in given if e[0] in mine], [e for e in given if e[0] not in mine]
    block = next((new for at, new in ours if at == OURS_AT), b"")
    if len(block) > OTHER and block[-OTHER:] != dict(code())[OURS_AT][-OTHER:]:  # it hands on to somebody
        target = OURS_AT + len(block) - OTHER + struct.unpack_from("<i", block, len(block) - OTHER + 1)[0]
        if not 0 <= target < OURS_AT:
            return [], given
        others.append((TEXT_AT, _jump(TEXT_AT, target)))
        if others[-1] not in known(others):
            return [], given
    return (ours, others) if sorted(ours) == sorted(edits(others)) else ([], given)


def main() -> None:
    write_code(CODE, "The GF1's code for MIN. SHTR SPEED, from shutter.S and link.ld: `uv run python -m lumixfw.minshutter`.", compile_code)


def compile_code(tool, work: Path) -> list[tuple[int, bytes]]:
    """The code from its source. `tool`: name -> path of a toolchain program."""
    return build_code(tool, work, SOURCE)


if __name__ == "__main__":
    main()
