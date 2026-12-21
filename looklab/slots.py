"""Which look sits in each of the eight FILM LOOK slots: the FILMFX.CFG for the card.

A slot names a flashed look, or a look file of your own (out/edits, out/fits). Your own looks reach the
camera through FILMFX.LKS (card.py), which replaces a flashed look; so each one chosen here takes over a
flashed look that no slot uses, and the slot line names the new id. Both files are written together.
"""

import re
from pathlib import Path

from . import card
from .looks import Look, LookError

SLOTS = 8
DEFAULT_CFG = Path(__file__).resolve().parents[1] / "card" / "FILMFX.CFG"
_LINE = re.compile(r"filmlook\.slot([1-8])=")


def current(text: str) -> list[str | None]:
    """The look ids a FILMFX.CFG names for slots 1..8 (None where it names none)."""
    out: list[str | None] = [None] * SLOTS
    for line in text.splitlines():
        m = _LINE.match(line.strip())
        if m:
            out[int(m.group(1)) - 1] = line.strip().split("=", 1)[1].strip()
    return out


def generate(template: str, ids: list[str]) -> str:
    """`template` with its eight slot lines set to `ids`; its other lines (comment, options) stay."""
    if len(ids) != SLOTS:
        raise LookError(f"{SLOTS} slots, not {len(ids)}")
    lines, seen = [], set()
    for line in template.splitlines():
        m = _LINE.match(line.strip())
        if m:
            n = int(m.group(1))
            line, seen = f"filmlook.slot{n}={ids[n - 1]}", seen | {n}
        lines.append(line)
    for n in range(1, SLOTS + 1):
        if n not in seen:
            lines.append(f"filmlook.slot{n}={ids[n - 1]}")
    return "".join(line + "\r\n" for line in lines)


def plan(flashed: list[Look], picks: list[str], own: dict[str, Look], template: str, cam) -> tuple[str, str | None, list]:
    """(FILMFX.CFG text, FILMFX.LKS text or None, [(replaced id, look)]) for eight picks.

    A pick is a flashed look's id, or a key of `own` (a look file of yours)."""
    if len(picks) != SLOTS:
        raise LookError(f"choose a look for each of the {SLOTS} slots")
    flashed_ids = [x.id for x in flashed[1:]]
    if len(set(picks)) != SLOTS:
        raise LookError("a look can sit in one slot only: the menu would show it twice")
    ids, mine = [], []
    for pick in picks:
        if pick in own:
            mine.append(own[pick])
            ids.append(own[pick].id)
        elif pick in flashed_ids:
            ids.append(pick)
        else:
            raise LookError(f"{pick}: not a flashed look or a look file of yours")
    free = [i for i in flashed_ids if i not in picks]
    entries = list(zip(free, mine))  # at most eight of the 25 are in use, so there are enough
    lks = None
    if entries:
        lks = card.generate(flashed, entries)
        card.check_range(flashed, entries, cam)
    return generate(template, ids), lks, entries


def write(folder: Path, cfg: str, lks: str | None) -> list[Path]:
    """FILMFX.CFG, and FILMFX.LKS if there is one (an older one in `folder` is removed)."""
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "FILMFX.CFG").write_bytes(cfg.encode("ascii"))
    stale = folder / card.NAME
    if lks is None:
        stale.unlink(missing_ok=True)
        return [folder / "FILMFX.CFG"]
    stale.write_bytes(lks.encode("ascii"))
    return [folder / "FILMFX.CFG", stale]
