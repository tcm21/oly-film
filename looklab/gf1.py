"""A look's tone as film mode curves for the Panasonic GF1 (firmware 1.22). Portra 400's was tried on a camera (Dec 23).

A GF1 tone curve is 70 bytes: 28 segments, each a 4-bit shift (the segment is 1 << shift wide on a
scale of 16384) and a 16-bit word (how far the curve rises over it, full scale 512). It goes from
linear sensor values to the picture, so a look's tone is put on top of a stock curve, not in its
place: new = T(stock). A film mode has five curves, for contrast -2 to +2; all five get the look.

T is the look's change of a grey of the stock E-P2 JPEG, in the E-P2's own terms (camera.py):

    back through the contrast curve 0 -> the fitted R, G and B maps, weighted to brightness
      -> the look's contrast curve -> its Highlight and Shadow, or the fitted brightness map

Highlight and Shadow, and the order, are fovea's (`sdk/projects/main/main_curve_px.c` and
`main_curve.c`, MIT, Josef Gajdusek; see NOTICE.md). The E-P2 plugin applies Highlight and Shadow, not the maps.

A look's warmth, and as much of its toning as a red and a blue gain can show (gf1colour.gains), goes in by a small change
of the firmware's code (lumixfw/gains.S). Without it, `adjust` finds the nearest step of the camera's own white balance
adjustment.

Colour is in gf1colour.py. The GF1 applies its curve to R, G and B each, so a harder curve also makes colours
stronger; the colour tables are fitted with that in mind.
"""

import hashlib
import struct
from dataclasses import dataclass

import numpy as np

from lumixfw import patch as gf1

from .camera import CONTRAST, Y601, Camera, highlight_shadow
from .looks import MAP_N, Look

SIZE, WORDS = 70, 14  # a curve's length, and where its 28 words start
FULL = 512
WORD_MAX = 82  # the largest word in the stock curves; how wide the register is, is not known
LEVELS = ("-2", "-1", "0", "+1", "+2")


def _run(at: int, n: int = 5) -> tuple[int, ...]:
    return tuple(at + SIZE * i for i in range(n))


# Where each mode's five curves are in the image (docs/notes/gf1/README.md). Standard B&W uses Standard's.
MODES = {
    "standard": _run(0x7FA000),
    "dynamic": _run(0x4A3640),
    "nature": _run(0x7FA15E, 2) + _run(0x7FA400, 3),
    "smooth": _run(0x7FA4D2, 4) + _run(0x7FA800, 1),
    "nostalgic": _run(0x7F9C8C),
    "vibrant": _run(0x7F9F18, 3) + _run(0x7F9C00, 2),
    "dynamic-bw": _run(0x7FA846),
    "smooth-bw": _run(0x7FA9A4, 1) + _run(0x7F9E00, 4),
}


class CurveError(Exception):
    pass


@dataclass(frozen=True)
class Curve:
    shifts: tuple[int, ...]
    words: tuple[int, ...]

    @property
    def x(self) -> np.ndarray:
        """The 29 knots' inputs."""
        return np.cumsum([0] + [1 << s for s in self.shifts])

    @property
    def y(self) -> np.ndarray:
        return np.cumsum((0,) + self.words)

    def at(self, x) -> np.ndarray:
        return np.interp(x, self.x, self.y)


def decode(raw: bytes) -> Curve:
    w = struct.unpack("<35H", raw)
    return Curve(tuple(v >> s & 15 for v in w[:7] for s in (0, 4, 8, 12)), w[7:])


def encode(c: Curve) -> bytes:
    heads = [sum(s << 4 * k for k, s in enumerate(c.shifts[i:i + 4])) for i in range(0, 28, 4)]
    return struct.pack("<35H", *heads, *c.words)


def body(stock: bytes) -> bytes:
    """The stock update file's image; refuses any other file."""
    if hashlib.sha256(stock).hexdigest() != gf1.STOCK_SHA256:
        raise CurveError("not the stock GF1 1.22 update file (GF1__122.bin)")
    return gf1.deframe(stock)


def tone(camera: Camera, look: Look):
    """T: the brightness 0..1 the look gives a grey that is v (0..1) in the stock picture."""
    maps = look.maps and {c: np.array(m) / 1023 for c, m in look.maps.items()}
    at = np.append(np.arange(MAP_N - 1) * 16, 1023) / 1023

    def t(v):
        v = np.clip(np.asarray(v, float), 0, 1)
        contrast = look.picture.get("contrast", 0)
        if maps or contrast:
            u = camera._backward(CONTRAST[0], v)
            if maps:
                u = sum(k * np.interp(u, at, maps[c]) for k, c in zip(Y601, "rgb"))
            v = camera._forward(CONTRAST[contrast], u)
        if maps:
            v = np.interp(v, at, maps["y"])
        return highlight_shadow(v, look.curve)

    grid = np.linspace(0, 1, 1025)
    rising = np.maximum.accumulate(t(grid))  # as fovea does: never falling
    if np.array_equal(rising, t(grid)):
        return t
    return lambda v: np.interp(v, grid, rising)


@dataclass(frozen=True)
class Made:
    at: int  # the curve's place in the image
    old: Curve
    new: Curve
    miss: float  # the furthest the new curve is from the wanted one past its first segment, of 255
    capped: int  # words held at WORD_MAX


def _base(c: Curve, x):
    """A base curve at another layout's knots. The black and white curves run on to 16640, with 514
    instead of 512, so past its end a base keeps its last slope that far."""
    end = c.x[-1]
    if end >= 16640:
        return c.at(x)
    over = np.clip(np.asarray(x) - end, 0, 16640 - end)
    return c.at(x) + over * c.words[-1] / (1 << c.shifts[-1])


def _apply(t, y):
    """T on the 0..512 scale; what a stock curve has past 512 stays on top."""
    return FULL * t(np.minimum(y, FULL) / FULL) + np.maximum(y - FULL, 0)


def make(image: bytes, t, mode: str, base: str = "standard") -> list[Made]:
    """The five curves of `mode` with tone T on top of the base mode's curves, level by level."""
    out = []
    for at, under in zip(MODES[mode], MODES[base]):
        old, stock = decode(image[at:at + SIZE]), decode(image[under:under + SIZE])
        wanted = np.rint(_apply(t, _base(stock, old.x)))
        words, y, capped = [], 0, 0
        for target in wanted[1:]:
            w = int(target) - y  # from where the curve really is, so no error adds up
            capped += w > WORD_MAX
            words.append(max(0, min(w, WORD_MAX)))
            y += words[-1]
        new = Curve(old.shifts, tuple(words))
        x = np.arange(old.x[1], 16385, 16)
        miss = float(np.max(np.abs(new.at(x) - _apply(t, _base(stock, x))))) / FULL * 255
        out.append(Made(at, old, new, miss, capped))
    return out


def notes(look: Look, mode: str, colour: bool = False) -> list[str]:
    """What the user should know about this look in this mode."""
    out = [] if colour else ["tone only: the look's colour is not here, and the film mode keeps its own colour"]
    left = [name for name, there in (
        ("toning", any(look.toning) and not colour),
        ("saturation", look.picture.get("saturation", 0) and not colour), ("sharpness", look.picture.get("sharpness", 0)),
        ("grain", look.grain_level), ("halation", look.halation), ("Color Chrome", look.cce)) if there]
    if left:
        out.append(f"also left out: {', '.join(left)}")
    if look.maps:
        out.append("R, G and B maps are merged into one brightness curve")
    if look.matrix[:3] == look.matrix[3:6] == look.matrix[6:] and not mode.endswith("-bw"):
        out.append("this look is black and white: use --mode dynamic-bw or smooth-bw")
    if mode == "standard":
        out.append("Standard B&W shares these curves and changes too")
    return out


# The camera's white balance adjustment: 19 x 19 words each for red and blue, 256 is 1 (FUN_7bc7a056). Columns go from 9
# steps amber to 9 blue, rows from 9 magenta to 9 green.
ADJUST_R, ADJUST_B, ADJUST_N = 0x61C234, 0x61C506, 19


def adjust(image: bytes, gains: tuple[int, int]) -> str:
    """The white balance adjustment nearest to these gains, such as "A2 G1"; "" if no step is nearer than none."""
    r, b = (np.frombuffer(image, "<u2", ADJUST_N ** 2, at).reshape(ADJUST_N, ADJUST_N) / 256 for at in (ADJUST_R, ADJUST_B))
    red, blue = (1 + v / 1000 for v in gains)
    row, col = np.unravel_index(np.argmin(np.log(r / red) ** 2 + np.log(b / blue) ** 2), r.shape)
    across, up = int(col) - 9, int(row) - 9
    return " ".join(f"{name[v > 0]}{abs(v)}" for name, v in (("AB", across), ("MG", up)) if v)


def gain_edits(gains: dict[str, tuple[int, int]]) -> str:
    """The lines `gf1fw patch --edits` reads for the red and blue gains (per mille to add) of the film modes that hold a
    look. Nostalgic's own two bytes go to 100: Panasonic's would warm the look too."""
    out = []
    if "nostalgic" in gains:
        out.append(("Nostalgic's own gains with auto white balance, per cent", (gf1.NOSTALGIC_WB, bytes([100, 100]))))
    if any(map(any, gains.values())):
        out.append(("code: a red and a blue gain for each film mode", gf1.gains(gains)))
    return "".join(f"# {what}\n{at:#08x}={raw.hex()}\n" for what, (at, raw) in out)


def exposure_edits(modes) -> str:
    """The lines that take Panasonic's own exposure shift out of the film modes that hold a look; "" when none of them has one."""
    lines = "".join(f"{at:#08x}={raw.hex()}\n" for at, raw in gf1.exposure(modes))
    return lines and "# code: auto exposure as in Standard\n" + lines


def level_edits(levels: dict[str, tuple[int, int]]) -> str:
    """The lines `gf1fw patch --edits` reads for the red and blue black level of the film modes; "" when none moves."""
    if not any(map(any, levels.values())):
        return ""
    return "# code: a red and a blue black level for each film mode, in photos\n" + "".join(
        f"{at:#08x}={raw.hex()}\n" for at, raw in gf1.levels(levels))


def warmth_note(image: bytes, gains: tuple[int, int], mode: str, built_in: bool = True, what: str = "its warmth or coolness") -> str:
    """What to know about a look's gains, or "". `built_in`: gain_edits is in the image. `what`: what they stand for."""
    if not any(gains) or mode.endswith("-bw"):
        return ""
    if built_in:
        return f"{what} is in it"
    step = adjust(image, gains)
    by_hand = f"set the camera's white balance adjustment to {step}" if step else "too small for the camera's white balance adjustment"
    if mode == "nostalgic":
        by_hand += "; with auto white balance the mode still adds Panasonic's own warmth, red +8 %, blue -10 %"
    return f"{what.replace('part of ', '')} is not in it: {by_hand}"


def edits(made: list[Made], comments: list[str]) -> str:
    """The text `gf1fw patch --edits` reads: the 28 words of each curve that changed."""
    lines = [f"# {c}" for c in comments]
    for level, m in zip(LEVELS, made):
        if m.new != m.old:
            lines += [f"# contrast {level}", f"{m.at + WORDS:#08x}={encode(m.new)[WORDS:].hex()}"]
    return "\n".join(lines) + "\n"
