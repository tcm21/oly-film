""".cube 3D LUTs (Adobe Cube LUT Specification 1.0): read, write and apply.

A table has shape (n, n, n, 3) and is indexed [r, g, b]. In the file red changes fastest, then
green, then blue. Needs numpy.
"""

from dataclasses import dataclass
from pathlib import Path

import numpy as np

MAX_SIZE = 256
# LUT_3D_INPUT_RANGE is DaVinci Resolve's way to give one domain for all three channels
_DOMAIN = ("DOMAIN_MIN", "DOMAIN_MAX", "LUT_3D_INPUT_RANGE")


class CubeError(Exception):
    pass


@dataclass(frozen=True)
class Cube:
    table: np.ndarray
    title: str = ""
    domain_min: tuple[float, ...] = (0.0, 0.0, 0.0)
    domain_max: tuple[float, ...] = (1.0, 1.0, 1.0)

    @property
    def size(self) -> int:
        return len(self.table)

    def apply(self, rgb) -> np.ndarray:
        """The cube's output for RGB values of shape (..., 3), trilinear between its points."""
        lo, hi = np.array(self.domain_min), np.array(self.domain_max)
        at = np.clip((np.asarray(rgb, float) - lo) / (hi - lo), 0, 1) * (self.size - 1)
        i = np.minimum(at.astype(int), self.size - 2)
        f = at - i
        out = 0
        for corner in np.ndindex(2, 2, 2):
            weight = np.prod(np.where(corner, f, 1 - f), axis=-1, keepdims=True)
            out = out + weight * self.table[tuple(i[..., c] + corner[c] for c in range(3))]
        return out


def grid(size: int) -> np.ndarray:
    """The input of each point of a cube on 0..1, shape (size, size, size, 3)."""
    x = np.linspace(0, 1, size)
    return np.stack(np.meshgrid(x, x, x, indexing="ij"), -1)


def write(path: Path, cube: Cube, comments: list[str] = ()) -> None:
    path.write_text(text(cube, comments), encoding="utf-8", newline="\n")


def text(cube: Cube, comments: list[str] = ()) -> str:
    """The file's content."""
    lines = [f'TITLE "{cube.title}"'] if cube.title else []
    lines += [f"# {c}" for c in comments]
    lines.append(f"LUT_3D_SIZE {cube.size}")
    for key, value, default in (("DOMAIN_MIN", cube.domain_min, 0.0), ("DOMAIN_MAX", cube.domain_max, 1.0)):
        if tuple(value) != (default,) * 3:
            lines.append(f"{key} " + " ".join(f"{v:g}" for v in value))
    rows = cube.table.transpose(2, 1, 0, 3).reshape(-1, 3)
    lines += [f"{r:.6f} {g:.6f} {b:.6f}" for r, g, b in rows.tolist()]
    return "\n".join(lines) + "\n"


def read(path: Path) -> Cube:
    def numbers(words: list[str], n: int, where: str) -> list[float]:
        try:
            values = [float(w) for w in words]
        except ValueError:
            values = []
        if len(values) != n or not np.all(np.isfinite(values)):
            raise CubeError(f"{path.name}: {where}: not {n} numbers")
        return values

    title, size, domain, rows = "", None, {}, []
    text = path.read_text(encoding="utf-8-sig", errors="replace")
    for number, line in enumerate(text.splitlines(), 1):
        words = line.split()
        if not words or words[0].startswith("#"):
            continue
        where, key = f"line {number}", words[0]
        if not key[0].isalpha() or key.lower() in ("nan", "inf"):
            rows.append(numbers(words, 3, where))
        elif rows:
            raise CubeError(f"{path.name}: {where}: {key} after the table started")
        elif key == "TITLE":
            title = line.split(None, 1)[1].strip().strip('"') if len(words) > 1 else ""
        elif key == "LUT_3D_SIZE":
            value = numbers(words[1:], 1, where)[0]
            if value != int(value) or not 2 <= value <= MAX_SIZE:
                raise CubeError(f"{path.name}: {where}: size {words[1]} is not 2..{MAX_SIZE}")
            size = int(value)
        elif key in _DOMAIN:
            domain[key] = numbers(words[1:], 2 if key == "LUT_3D_INPUT_RANGE" else 3, where)
        else:
            raise CubeError(f"{path.name}: {where}: {key} is not supported (3D LUTs only)")
    if size is None:
        raise CubeError(f"{path.name}: no LUT_3D_SIZE")
    if len(rows) != size ** 3:
        raise CubeError(f"{path.name}: {len(rows)} table lines, not {size ** 3}")
    lo, hi = domain.get("DOMAIN_MIN", [0.0] * 3), domain.get("DOMAIN_MAX", [1.0] * 3)
    if "LUT_3D_INPUT_RANGE" in domain:
        lo, hi = ([v] * 3 for v in domain["LUT_3D_INPUT_RANGE"])
    if not all(b > a for a, b in zip(lo, hi)):
        raise CubeError(f"{path.name}: the domain's maximum is not above its minimum")
    table = np.array(rows).reshape(size, size, size, 3).transpose(2, 1, 0, 3)
    return Cube(table, title, tuple(lo), tuple(hi))
