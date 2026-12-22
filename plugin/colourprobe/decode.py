"""Tables from colourprobe's FILMFX.LOG: python plugin/colourprobe/decode.py FILMFX.LOG

One block for each pass recorded. The matrix is in 1/128 (1.0 = 0x80), rows as the camera stores them. A curve is an
address and a sum: same sum, same curve. Its entries follow if the log has them (it was not in the firmware's image)."""

import re
import sys
from pathlib import Path


def _signed(v: int, bits: int) -> int:
    return v - (1 << bits) if v >> (bits - 1) else v


def _halves(words: list[int]) -> list[int]:
    return [_signed(h, 16) for w in words for h in (w >> 16, w & 0xFFFF)]


def _bytes(w: int) -> list[int]:
    return list(w.to_bytes(4, "big"))


def read(text: str) -> tuple[list[dict], dict[int, dict[int, list[int]]]]:
    """The events, and the curves by address and sum."""
    events: list[dict] = []
    curves: dict[int, dict[int, list[int]]] = {}
    entries: list[int] = []
    e: dict = {}
    for line in text.splitlines():
        line = re.sub(r"^\[ *\d+\.\d+\] ", "", line.strip())
        if m := re.match(r"#(\d+) t(\d+) m(\d+) l(\d)$", line):
            e = dict(zip(("n", "second", "mode", "live"), map(int, m.groups())))
            events.append(e)
            continue
        if m := re.match(r"curve \d+ at (\w+) sum (\w+)$", line):
            entries = curves.setdefault(int(m[1], 16), {}).setdefault(int(m[2], 16), [])
            continue
        if not (m := re.match(r"([swmbncv])((?: [0-9a-f]+){4})$", line)):
            continue
        w = [int(v, 16) for v in m[2].split()]
        if m[1] == "v":
            entries += [h for v in w for h in (v >> 16, v & 0xFFFF)]
        elif m[1] == "s":
            e["iso"] = _signed(w[0], 32)
            sharp, contrast, gradation, e["ucExpose"] = _bytes(w[1])
            saturation, e["ucType"], e["noise filter"], _ = _bytes(w[2])
            for name, v in (("sharpness", sharp), ("contrast", contrast), ("gradation", gradation),
                            ("saturation", saturation)):
                e[name] = _signed(v, 8)
            e["picture mode"], e["ucFunc"], e["ucTcp"], _ = _bytes(w[3])
        elif m[1] == "w":
            e["black"] = [w[0] & 0xFFFF, w[0] >> 16, w[1] & 0xFFFF, w[1] >> 16]  # in memory order
            e["coring"], e["strength"] = w[2], w[3]
        elif m[1] == "m":
            e["matrix"] = _halves(w)
        elif m[1] == "b":
            e["base"] = _halves(w)
        elif m[1] == "n":
            e["matrix"].append(_signed(w[0], 16))
            e["base"].append(_signed(w[1], 16))
            e["flags"], e["param flags"] = w[2], w[3]
        else:
            e["tone"], e["gamma"] = (w[0], w[1]), (w[2], w[3])
    return events, curves


def table(events: list[dict], curves: dict[int, dict[int, list[int]]]) -> str:
    out = []
    for e in events:
        if "gamma" not in e:
            out.append(f"#{e['n']}: cut short")
            continue
        out.append(f"#{e['n']} at {e['second']} s: {'live view' if e['live'] else 'still'}, mode {e['mode']}, "
                   f"picture mode {e['picture mode']}, ISO {e['iso']}")
        out.append("  " + ", ".join(f"{k} {e[k]}" for k in ("sharpness", "contrast", "saturation", "gradation",
                                                            "noise filter", "ucType", "ucFunc", "ucTcp"))
                   + f", ucExpose 0x{e['ucExpose']:02X}")
        out.append(f"  black levels {e['black']}, sharpening strength {e['strength']} coring {e['coring']}, "
                   f"flags {e['flags']:08X}, shot flags {e['param flags']:08X}")
        for name in ("matrix", "base"):
            m = e[name]
            out.append(f"  {name:6} " + " | ".join(" ".join(f"{v:5}" for v in m[i:i + 3]) for i in (0, 3, 6)))
        out.append("  tone %08X sum %08X, gamma %08X sum %08X" % (*e["tone"], *e["gamma"]))
    for at, sums in curves.items():
        for total, entries in sums.items():
            out.append(f"curve {at:08X} sum {total:08X}: {len(entries)} entries")
            out += ["  " + " ".join(f"{v:4}" for v in entries[i:i + 16]) for i in range(0, len(entries), 16)]
    return "\n".join(out)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    print(table(*read(Path(sys.argv[1]).read_text("latin-1"))))
