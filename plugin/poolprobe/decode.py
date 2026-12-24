"""A table from poolprobe's FILMFX.LOG: python plugin/poolprobe/decode.py FILMFX.LOG

One line for each pass kept. A shot starts after a pause of a second, so a burst is one block. For the passes that make a
JPEG it says where a picture with its strip of grain texture would have found room (docs/notes/xz1/README.md, Grain)."""

import re
import sys
from pathlib import Path

HEAP_BLOCK, HEAP_NEED = 0x3310C0, 7
POOL_BLOCK, PICTURE = 0x3DFE0, 3648 * 2736 * 2
STRIP = 84 * 3648 * 2 + 471 * 512  # texture rows and their source, as the E-P2's grain.c
POOL_NEED = -(-(PICTURE + STRIP) // POOL_BLOCK)
CLASSES = (2, 4, 8, 0xA, 0xB, 0xC, 0x16)


def _memory(marks: int, pool: int) -> dict:
    return {"heap": marks >> 16, "frames": marks >> 8 & 0xFF, "frames free": marks & 0xFF,
            "others": [c for i, c in enumerate(CLASSES) if pool >> 24 >> i & 1],
            "pool free": pool >> 12 & 0xFFF, "pool run": pool & 0xFFF}


def longest_free(used: int, n: int) -> int:
    return max(len(r) for r in f"{used:0{n}b}".split("1"))


def room(m: dict) -> list[str]:
    """Where the picture and its texture fit."""
    found = []
    if longest_free(m["heap"], 16) >= HEAP_NEED:
        found.append("heap")
    # with nothing in the pool yet, the camera's allocator first wants raw frames 5 to 8 free
    if m["pool run"] >= POOL_NEED and not m["others"] and (m["pool free"] < 0x100 or not m["frames"] & 0xF0):
        found.append("pool")
    if longest_free(m["frames"], 8) >= 2 and not m["others"] and m["pool free"] == 0x100:
        found.append("two frames")
    return found


def read(text: str) -> tuple[list[dict], list[dict]]:
    """The passes, and the memory at rest at each report. Only the last start in the log."""
    passes: list[dict] = []
    idle: list[dict] = []
    for raw in text.splitlines():
        line = re.sub(r"^\[ *\d+\.\d+\] ", "", raw.strip())
        if line.startswith("poolprobe: loaded"):
            passes, idle = [], []
        if not re.fullmatch(r"(?:[pmaz]|idle)(?: [0-9a-f]{8})+", line):
            continue
        kind, *words = line.split()
        v = [int(w, 16) for w in words]
        if kind == "p":
            passes.append({"n": v[0] >> 16, "mode": v[0] >> 8 & 0xFF, "code": v[0] & 0xFF, "gap": v[1], "us": v[2],
                           "status": v[3]})
        elif kind == "idle":
            idle.append(_memory(*v))
        elif passes and kind == "m":
            passes[-1] |= _memory(v[0], v[1]) | {"ctrl": v[2], "weights": v[3]}
        elif passes and kind == "a":
            passes[-1] |= dict(zip(("in", "out", "jpeg", "budget"), v))
        elif passes:
            passes[-1] |= {"in size": (v[0] & 0xFFFF, v[0] >> 16), "out size": (v[1] & 0xFFFF, v[1] >> 16),
                           "flags": v[2]}
    return passes, idle


def _marks(m: dict) -> str:
    bits = lambda used, n: "".join("X" if used >> i & 1 else "." for i in range(n))  # noqa: E731
    return (f"heap {bits(m['heap'], 16)} frames {bits(m['frames'], 8)} pool {m['pool free']:3}/{m['pool run']:3}"
            + (f" classes {' '.join(f'{c:x}' for c in m['others'])}" if m["others"] else ""))


def table(passes: list[dict], idle: list[dict]) -> str:
    out = []
    for p in passes:
        if p["gap"] > 1_000_000 or p is passes[0]:
            out.append("")
        line = (f"{p['n']:3} mode {p['mode']:2} code {p['code']:02x} gap {p['gap'] / 1000:8.1f} took {p['us'] / 1000:6.1f} ms"
                f"  {p['in size'][0]:4}x{p['in size'][1]:<4} -> {p['out size'][0]:4}x{p['out size'][1]:<4}  {_marks(p)}")
        if p["mode"] in (0, 1, 21) and p["out size"][0] >= 3000:
            line += "  ROOM: " + (", ".join(room(p)) or "none")
        if p["mode"] == 24:
            line += f"  weights {p['weights'] >> 16:x} {p['weights'] & 0xFFFF:x}"
        if p["status"]:
            line += f"  status {p['status']:04x}"
        out.append(line)
    return "\n".join([*out, "", *(f"at rest: {_marks(m)}" for m in idle)])


if __name__ == "__main__":
    print(table(*read(Path(sys.argv[1]).read_text(encoding="latin-1"))))
