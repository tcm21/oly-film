"""The card file of looks, C:\\FILMFX.LKS, which replaces flashed looks without a reflash.

The format and its rules are those of the plugin's parser, plugin/filmlook/lookfile.c (lookfile.h).
The camera drops a wrong entry without a word; here it is an error.
"""

import dataclasses
import re

from .looks import ONE, TONING_MAX, WARMTH_MAX, Look, LookError

CURVE_MAX = 40  # tenths of a step: -4..4

NAME = "FILMFX.LKS"
CURVES = ("highlight", "shadow")
VERSION = "looks=1"
SIZE_LIMIT = 8192  # LOOKFILE_BUF: the file must be smaller
KEEP = 127
TONES = ("sharpness", "contrast", "saturation")
FL_LIMIT = 0x200  # plugin/filmlook/main.c: a composed entry at or past this leaves the image stock
_FONT = re.compile(r"[A-Za-z0-9 .<>%/-]+")  # what osdtext.c draws
_ID = re.compile(r"_*[A-Za-z0-9][A-Za-z0-9_]*")


def _need(ok: bool, what: str) -> None:
    if not ok:
        raise LookError(what)


def _name(text: str, most: int, what: str) -> str:
    _need(len(text) <= most and bool(_FONT.fullmatch(text)),
          f"{what}: {text!r} is not 1..{most} of the camera's characters (A-Z 0-9 space - . < > % /)")
    return text


def replace(flashed: list[Look], entries: list[tuple[str, Look]]) -> list[Look]:
    """The looks the camera has with `entries` (flashed id -> new look) over the flashed ones."""
    ids = [x.id for x in flashed]
    out = list(flashed)
    done = set()
    for old, new in entries:
        _need(old in ids[1:], f"{old}: not a flashed look that can be replaced")
        at = ids.index(old)
        _need(at not in done, f"{old}: replaced twice")
        _need(bool(_ID.fullmatch(new.id)) and len(new.id) <= 14,
              f"{new.id}: an id is at most 14 letters, digits and _")
        _need(all(new.id not in (ids[k], out[k].id) for k in range(len(out)) if k != at),
              f"{new.id}: another look has this id; give the file another name")
        _name(new.label, 14, f"{new.id}: label")
        _name(new.menu, 7, f"{new.id}: menu")
        _need(len(new.warmth) == 2 and all(abs(v) <= WARMTH_MAX for v in new.warmth),
              f"{new.id}: warmth must be two values within +-{WARMTH_MAX}")
        _need(all(abs(round(10 * v)) <= CURVE_MAX for v in curve_of(new).values()),
              f"{new.id}: Highlight and Shadow must be within -4..4")
        _need(len(new.toning) == 6 and all(abs(v) <= TONING_MAX for v in new.toning),
              f"{new.id}: toning must be six values within +-{TONING_MAX}")
        _need(all(-0x8000 <= v <= 0x7FFF for v in new.matrix)
              and all(sum(new.matrix[r:r + 3]) == ONE for r in (0, 3, 6)),
              f"{new.id}: matrix rows must sum to {ONE}")
        out[at] = new
        done.add(at)
    return out


def curve_of(x: Look) -> dict:
    """The look's Highlight and Shadow, only those that are not 0."""
    return {k: v for k, v in x.curve.items() if v}


def generate(flashed: list[Look], entries: list[tuple[str, Look]]) -> str:
    replace(flashed, entries)  # the checks
    lines = [VERSION, "# replace|id|label|menu name|matrix (Q12)|sharpness,contrast,saturation"
                      "[|warmth R,B[|Highlight,Shadow[|toning]]]"]
    for old, x in entries:
        tones = ",".join(str(x.picture.get(k, KEEP)) for k in TONES)
        # each optional field is there only when a later one is: the older files have none
        curve = [round(10 * curve_of(x).get(k, 0)) for k in CURVES]
        toning = list(x.toning) if any(x.toning) else []
        tail = []
        if any(x.warmth) or any(curve) or toning:
            tail.append(f"{x.warmth[0]},{x.warmth[1]}")
        if any(curve) or toning:
            tail.append(f"{curve[0]},{curve[1]}")
        if toning:
            tail.append(",".join(map(str, toning)))
        suffix = "".join(f"|{t}" for t in tail)
        lines.append(f"{old}|{x.id}|{x.label}|{x.menu}|{','.join(map(str, x.matrix))}|{tones}{suffix}")
    text = "".join(line + "\r\n" for line in lines)
    _need(len(text) < SIZE_LIMIT, f"the file would be {len(text)} bytes; the camera takes under {SIZE_LIMIT}")
    return text


def read(flashed: list[Look], text: str) -> list[Look]:
    """The looks the camera has with a card file holding `text`."""
    lines = [x.removesuffix("\r") for x in text.split("\n")]
    lines = [x for x in lines if x and not x.startswith("#")]
    _need(len(text) < SIZE_LIMIT and bool(lines) and lines[0] == VERSION,
          f"not a card file of looks: under {SIZE_LIMIT} bytes, first line {VERSION}")
    by_id = {x.id: x for x in flashed}
    entries = []
    for line in lines[1:]:
        try:
            old, ident, label, menu, matrix, tones, *more = line.split("|")
            matrix = tuple(int(v) for v in matrix.split(","))
            tones = [int(v) for v in tones.split(",")]
            _need(len(more) <= 3, "fields")
            warmth = tuple(int(v) for v in more[0].split(",")) if more else (0, 0)
            curve = tuple(int(v) for v in more[1].split(",")) if len(more) > 1 else (0, 0)
            toning = tuple(int(v) for v in more[2].split(",")) if len(more) > 2 else (0,) * 6
            _need(len(warmth) == 2 and len(curve) == 2 and len(toning) == 6, "fields")
        except ValueError:
            raise LookError(f"not an entry: {line!r}") from None
        _need(len(matrix) == 9 and len(tones) == 3 and all(v == KEEP or -2 <= v <= 2 for v in tones),
              f"not an entry: {line!r}")
        _need(all(abs(v) <= CURVE_MAX for v in curve) and all(abs(v) <= TONING_MAX for v in toning),
              f"not an entry: {line!r}")
        picture = {k: v for k, v in zip(TONES, tones) if v != KEEP}
        shift = {k: v / 10 for k, v in zip(CURVES, curve) if v}
        base = by_id.get(old, flashed[0])  # the fields the camera does not read
        entries.append((old, dataclasses.replace(base, id=ident, label=label, menu=menu, matrix=matrix,
                                                 picture=picture, curve=shift, maps=None, warmth=warmth,
                                                 toning=toning)))
    return replace(flashed, entries)


def check_range(flashed: list[Look], entries: list[tuple[str, Look]], cam) -> None:
    """The composed matrices, with the camera's usual matrix, stay where the flashed looks have been,
    and no new look composes to another's: a photo records only that matrix."""
    from .camera import compose  # numpy, which `header` does without

    most = max(abs(v) for x in flashed for v in compose(x.matrix, cam))
    table = replace(flashed, entries)
    for _, x in entries:
        twin = next((o.id for o in table if o.id != x.id and compose(o.matrix, cam) == compose(x.matrix, cam)), None)
        _need(twin is None, f"{x.id}: the camera gets the same matrix as with {twin}; photos cannot tell them apart")
    for _, x in entries:
        got = max(map(abs, compose(x.matrix, cam)))
        _need(got <= most < FL_LIMIT,
              f"{x.id}: its matrix reaches 0x{got:X} with the camera's; the flashed looks reach 0x{most:X}, "
              f"and at 0x{FL_LIMIT:X} the camera leaves the picture stock")

