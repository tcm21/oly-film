"""A set power for the GF1's built-in flash: full to 1/32 in whole stops, picked with the rear dial on FORCED FLASH ON in the quick menu
(docs/notes/gf1/22-flash-power.md).

The camera's side is lumixfw/flashpower/. Its bytes are kept in flashpower/code.txt, so a build needs no compiler;
`uv run python -m lumixfw.flashpower` makes them again, and a test compares. Goes with the looks of `cardlooks` and the menu row of
`minshutter`, or without: all three take over the function that gives the screen its texts, and this code comes first and hands on.
"""

import struct
from functools import cache
from pathlib import Path

from . import minshutter
from .cardlooks import build_code, known, read_code, write_code
from .minshutter import OTHER, TEXT_AT

SOURCE = Path(__file__).with_name("flashpower")
CODE = SOURCE / "code.txt"
KEPT = 0x74003CA9  # one byte of the camera's own settings
POWERS = {1: "FULL", 2: "1/2", 3: "1/4", 4: "1/8", 5: "1/16", 6: "1/32"}  # what it holds; anything else is TTL, as Panasonic meters
OURS_AT = 0x50F800


@cache
def code() -> tuple[tuple[int, bytes], ...]:
    """(image offset, bytes) of the change in Panasonic's own image."""
    return read_code(CODE)


def merge(others: list[tuple[int, bytes]] = ()) -> list[tuple[int, bytes]]:
    """`others`, with what `minshutter.merge` made if that goes in too, and the flash power in one list."""
    theirs = next((new for at, new in others if at == TEXT_AT), None)
    ours = dict(code())
    if theirs is not None:
        here = OURS_AT + len(ours[OURS_AT]) - OTHER
        target = TEXT_AT + struct.unpack("<i", theirs[1:])[0]
        ours[OURS_AT] = ours[OURS_AT][:-OTHER] + minshutter.jump(here, target).ljust(OTHER, b"\xcb")
    return [e for e in others if e[0] != TEXT_AT] + list(ours.items())


def split(given: list[tuple[int, bytes]]) -> tuple[list[tuple[int, bytes]], list[tuple[int, bytes]]]:
    """(ours, the others as they were before `merge`). Ours is empty, and the others all, if anything of ours is missing or differs, or
    if it hands on to code that is not there."""
    mine = dict(code())
    ours, others = [e for e in given if e[0] in mine], [e for e in given if e[0] not in mine]
    block = dict(ours).get(OURS_AT, b"")
    if len(block) > OTHER and block[-OTHER:] != mine[OURS_AT][-OTHER:]:  # it hands on to somebody
        target = OURS_AT + len(block) - OTHER + struct.unpack_from("<i", block, len(block) - OTHER + 1)[0]
        if not 0 <= target < OURS_AT:
            return [], given
        others.append((TEXT_AT, minshutter.jump(TEXT_AT, target)))
        if others[-1] not in minshutter.split(others)[0] + known(others):
            return [], given
    return (ours, others) if sorted(merge(others)) == sorted([e for e in others if e[0] != TEXT_AT] + ours) else ([], given)


def compile_code(tool, work: Path) -> list[tuple[int, bytes]]:
    """The code from its source. `tool`: name -> path of a toolchain program."""
    return build_code(tool, work, SOURCE)


def main() -> None:
    write_code(CODE, "The GF1's code for the flash power, from flashpower.S and link.ld: `uv run python -m lumixfw.flashpower`.", compile_code)


if __name__ == "__main__":
    main()
