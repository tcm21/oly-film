"""ISO LIMIT SET at OFF lets ISO AUTO go up to 3200 on the GF1, where Panasonic stops at 400 (docs/notes/gf1/20-min-shutter.md).

The camera's side is lumixfw/isomax/. Its bytes are kept in isomax/code.txt, so a build needs no compiler;
`uv run python -m lumixfw.isomax` makes them again, and a test compares. Goes with every other change.
"""

from functools import cache
from pathlib import Path

from .cardlooks import build_code, read_code, write_code

SOURCE = Path(__file__).with_name("isomax")
CODE = SOURCE / "code.txt"
OURS_AT = 0x50FF00


@cache
def _code() -> tuple[tuple[int, bytes], ...]:
    return read_code(CODE)


def edits() -> list[tuple[int, bytes]]:
    """(image offset, bytes) of the change in Panasonic's own image."""
    return list(_code())


def compile_code(tool, work: Path) -> list[tuple[int, bytes]]:
    """The code from its source. `tool`: name -> path of a toolchain program."""
    return build_code(tool, work, SOURCE)


def main() -> None:
    write_code(CODE, "The GF1's code for ISO LIMIT SET at OFF, from isomax.S and link.ld: `uv run python -m lumixfw.isomax`.", compile_code)


if __name__ == "__main__":
    main()
