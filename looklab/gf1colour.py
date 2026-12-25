"""A look's colour as a GF1 film mode's colour tables (firmware 1.22), with the model measured on Dec 23 and 24, 2026.

A film mode's colour is, for each contrast level and for tungsten and daylight, 4 cross terms, 4 gains and 12 + 12
signed bytes. From R', G', B' (each through the mode's curve, 0..255):

    Cb = gain[2 or 3] / 128 (B'-G') - cross[2 or 3] / 512 (R'-G')     first of each pair when the difference it
    Cr = gain[0 or 1] / 128 (R'-G') - cross[0 or 1] / 512 (B'-G')     multiplies is positive, else the second
    then both x (1 + s / 80), and a turn is added: Cb += h / 70 Cr0, Cr -= h / 70 Cb0,
    where Cb0 and Cr0 are the usual YCbCr of R', G', B', and s and h are blended between twelve hues

Fitted to photos of a chart in six film modes in daylight, then checked on new ones in daylight and in warm light, where
the tungsten tables work the same way (docs/notes/gf1/README.md, "Measured on the camera").

What these tables cannot do: tint a grey (toning, warmth: `gains`), or change how bright a colour is.
"""

import struct
from dataclasses import dataclass

import numpy as np

from lumixfw import patch

from . import gf1
from .camera import Y601, Camera, ycc
from .looks import Look

LIGHTS = ("tungsten", "daylight")
SAT, HUE, START = 1 / 80, 1 / 70, 20 / 30  # one step of s and h; hue number 0 is at 20 degrees
# (first 16-byte table, first 24-byte table, step between the 24-byte ones): five levels, tungsten then daylight
TABLES = {
    "standard": (0x7FA200, 0x7FA2C0, 32),
    "dynamic": (0x4A379E, 0x4A383E, 24),
    "nature": (0x7FA600, 0x7FA6C0, 32),
    "smooth": (0x7FAA00, 0x7FAAC0, 32),
    "nostalgic": (0x4A3ABE, 0x4A3B5E, 24),
    "vibrant": (0x4A392E, 0x4A39CE, 24),
}
# The lowest and highest value at each place (cross 4, gain 4, saturation 12, hue 12) that the model was seen to hold for: in
# Panasonic's tables and in made ones photographed on a camera. BOTH: the same for saturation times hue at each of the twelve hues.
# Teal Orange went past them in one place, orange, and came out wrong there (GF1 tests 5 and 6).
LOW = np.array([-80, 1, -44, -2,
                 56, 56, 56, 56,
                 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                 -48, -32, -51, -55, -26, -12, -48, -80, -68, -8, -24, -32], float)
HIGH = np.array([92, 92, 92, 88,
                 96, 112, 120, 116,
                 48, 64, 36, 54, 34, 69, 40, 72, 56, 64, 56, 48,
                 24, 23, 8, 11, 12, 17, 19, 24, 24, 24, 24, 24], float)
BOTH = np.array([2304, 2048, 231, 819, 264, 896, 768, 2304, 3264, 800, 1080, 768], float)
STEP = np.repeat([8.0, 2.0, 4.0, 4.0], (4, 4, 12, 12))  # how far a value moves for the same small change of the picture


@dataclass(frozen=True)
class Colour:
    at: tuple[int, int]  # the places of the 16 and the 24 bytes in the image
    level: int
    light: str
    old: tuple[int, ...]  # cross 4, gain 4, saturation 12, hue 12
    new: tuple[int, ...]
    before: float  # how far the colours are from the look with the mode's stock colour tables: mean of Cb, Cr distance, of 255
    after: float
    worst: float  # 95 % of the colours are nearer than this
    luma: float  # mean brightness difference left, which no colour table can change


def fits(look: Look, mode: str) -> bool:
    """Whether this look has a colour to put in this mode: not for black and white ones."""
    return mode in TABLES and not look.matrix[:3] == look.matrix[3:6] == look.matrix[6:]


def places(mode: str, level: int, light: int) -> tuple[int, int]:
    four, twelve, step = TABLES[mode]
    n = 2 * level + light
    return four + 16 * n, twelve + step * n


def read(image: bytes, at: tuple[int, int]) -> tuple[int, ...]:
    return struct.unpack_from("<8h", image, at[0]) + struct.unpack_from("<24b", image, at[1])


def pack(values) -> tuple[bytes, bytes]:
    return struct.pack("<8h", *values[:8]), struct.pack("<24b", *values[8:])


def place(rgb) -> tuple:
    """What `chroma` needs of R', G', B' whatever the tables: once for the many tables that a fit tries on the same colours."""
    red, blue = rgb[..., 0] - rgb[..., 1], rgb[..., 2] - rgb[..., 1]
    _, x, y = ycc(rgb)
    t = (np.arctan2(y, x) * 6 / np.pi - START) % 12
    i = np.floor(t).astype(int) % 12
    f = t - np.floor(t)
    return red, blue, np.where(red >= 0, 0, 1), np.where(blue >= 0, 0, 1), x, y, i, (i + 1) % 12, f, 1 - f


def chroma(rgb, tables, at: tuple | None = None):
    """Cb, Cr of R', G', B' (any scale) with one set of tables. `at`: `place(rgb)`, if it is known."""
    v = np.asarray(tables, float)
    red, blue, by_red, by_blue, x, y, i, after, f, rest = at or place(rgb)
    cb = v[6 + by_blue] / 128 * blue - v[2 + by_red] / 512 * red
    cr = v[4 + by_red] / 128 * red - v[by_blue] / 512 * blue
    def blend(w):
        return w[i] * rest + w[after] * f
    s, h = 1 + SAT * blend(v[8:20]), HUE * blend(v[20:])
    return s * cb + h * y, s * cr - h * x


def picture(rgb, tables):
    """Y, Cb, Cr of the JPEG."""
    return np.stack([rgb @ Y601, *chroma(rgb, tables)], -1)


def to_rgb(p):
    y, cb, cr = np.moveaxis(p, -1, 0)
    return np.stack([y + 1.402 * cr, y - 0.344136 * cb - 0.714136 * cr, y + 1.772 * cb], -1)


def samples(n: int = 36) -> np.ndarray:
    """R', G', B' in 0..1 of the colours to match: all hues, weak to fairly strong, dark to light."""
    hue = np.arange(n) * 6 / n
    ramp = np.clip(np.stack([np.abs(hue - 3) - 1, 2 - np.abs(hue - 2), 2 - np.abs(hue - 4)], -1), 0, 1)
    return np.concatenate([v * (1 - s + s * ramp) for v in (0.12, 0.18, 0.25, 0.4, 0.55, 0.7, 0.85) for s in (0.12, 0.25, 0.4, 0.55)])


def weights(cb, cr) -> np.ndarray:
    """How much a miss counts: against the colour's own strength, as the eye sees it, and double for skin and wood."""
    angle = np.degrees(np.arctan2(cr, cb)) % 360
    return (1 + np.clip(1 - np.abs(angle - 135) / 45, 0, 1)) * 0.12 / (np.hypot(cb, cr) + 0.06)


def _solve(residual, start, low, high, rounds: int = 25):
    """Least squares inside a box (Levenberg-Marquardt, numerical slopes)."""
    p, r = start.copy(), residual(start)
    damp = 1e-2
    for _ in range(rounds):
        slope = np.stack([(residual(p + d) - r) for d in np.eye(len(p)) * 0.25], -1) / 0.25
        free = ~(((p <= low) & (slope.T @ r > 0)) | ((p >= high) & (slope.T @ r < 0)))
        a, b = slope[:, free].T @ slope[:, free], slope[:, free].T @ r
        gained = 0.0
        for _ in range(8):
            q = p.copy()
            q[free] -= np.linalg.solve(a + damp * np.diag(np.diag(a)), b)
            q = np.clip(q, low, high)
            s = residual(q)
            if s @ s < r @ r:
                gained, p, r, damp = r @ r - s @ s, q, s, damp / 4
                break
            damp *= 4
        if gained <= 1e-6 * (r @ r):
            break
    return p


def make(image: bytes, camera: Camera, look: Look, curves, mode: str, base: str = "standard") -> list[Colour]:
    """The ten colour tables of `mode` that bring its picture nearest to the base mode's stock picture with the look's
    matrix, saturation and tone on it. `curves`: the mode's five made curves (gf1.make)."""
    still = Look(**{**look.__dict__, "warmth": (0, 0), "toning": (0,) * 6})  # greys stay grey
    rgb, out = samples(), []
    x = np.linspace(0, 16384, 4097)
    for level, made in enumerate(curves):
        at = gf1.MODES[base][level]
        stock = gf1.decode(image[at:at + gf1.SIZE])
        linear = np.interp(rgb * gf1.FULL, stock.at(x) + x * 1e-9, x)
        ours = np.clip(made.new.at(linear) / gf1.FULL, 0, 1)
        for light, name in enumerate(LIGHTS):
            under = read(image, places(base, level, light))
            shown = to_rgb(picture(rgb, under))
            keep = np.all((shown >= 0) & (shown <= 1), -1)
            want = camera.look(shown, still)
            keep &= np.all((want > 0.004) & (want < 0.996), -1)  # what the JPEG clips says nothing
            y, *target = ycc(want[keep])
            here = ours[keep]
            at = place(here)
            old = read(image, places(mode, level, light))
            start = np.clip(np.array(under, float), LOW, HIGH)
            count = weights(*target)

            def off(v):
                cb, cr = chroma(here, v, at)
                return cb - target[0], cr - target[1]

            def residual(p):  # and a slight pull to the base's tables, for what the colours do not settle
                v = start + p * STEP
                past = np.maximum(v[8:20] * np.abs(v[20:]) - BOTH, 0) / 100
                return np.concatenate([*(count * d for d in off(v)), p * 0.004, past])
            p = _solve(residual, np.zeros(32), (LOW - start) / STEP, (HIGH - start) / STEP)
            new = tuple(int(v) for v in np.clip(np.rint(start + p * STEP), LOW, HIGH))
            far = [255 * np.hypot(*off(np.array(v, float))) for v in (old, new)]
            out.append(Colour(places(mode, level, light), level, name, old, new, float(far[0].mean()), float(far[1].mean()),
                              float(np.quantile(far[1], 0.95)), float(255 * np.abs(here @ Y601 - y).mean())))
    return out


# RAW after white balance to R, G, B before the curve, rows to 1 (fitted to the chart in daylight; warm light is nearly alike)
SENSOR = np.array([[0.996, -0.048, 0.052], [-0.020, 0.951, 0.069], [-0.022, -0.017, 1.039]])
GAIN_MOST = 15  # per cent. Panasonic's own go to 108 and 90 in Nostalgic
WORTH = 0.8  # gains that leave more than this of the toning are not used
# Black levels in photos (lumixfw/levels.S), measured on a camera (GF1 test 8).
LEVEL_RAW = -1 / 4  # what one step up adds to its channel, in 12-bit RAW steps
RAW_STEP = 4.0  # curve input per RAW step after white balance
RAW_WB = np.array([[341, 263, 547], [508, 263, 370]]) / 263  # tungsten, daylight: a level's tint goes with the white balance
LEVEL_UNIT = 6  # steps, for the fit
LEVEL_WORTH = 0.15  # levels are used only if they take away this much more of the toning than gains alone


@dataclass(frozen=True)
class Toning:
    gains: tuple[int, int]  # red and blue, per cent to add; (0, 0) when no gain brings the greys nearer
    asked: float  # how far the look's toning moves the greys: mean of Cb, Cr distance, of 255
    left: float  # how far they are from it with the gains, and the levels if there are any
    levels: tuple[int, int] = (0, 0)  # steps to move the red and blue black level by


def _grey_tint(camera: Camera, look: Look):
    """Greys 0..1 of the look without its toning, and the Cb, Cr its toning gives them."""
    def jpeg(tint):
        return ycc(camera.look(greys, Look(**{**look.__dict__, "warmth": (0, 0), "toning": tint})))
    greys = np.repeat(np.linspace(0.03, 0.97, 48)[:, None], 3, 1)
    plain, toned = jpeg((0,) * 6), jpeg(look.toning)
    return plain[0], np.stack(toned[1:], -1) - np.stack(plain[1:], -1)


def toning(camera: Camera, look: Look, curves, colours: list[Colour], shadows: bool = False) -> Toning:
    """The red and blue gain that come nearest to a colour look's toning, with its made curves and tables at contrast 0.
    A gain before the curve tints the middle tones most and black and white not at all, so shadows and highlights with
    the same or only one tint come near; opposite tints do not. `shadows`: also use the red and blue black level, which tint the dark
    tones, where that helps."""
    if not any(look.toning):
        return Toning((0, 0), 0.0, 0.0)
    curve = curves[len(curves) // 2].new
    tables = [c.new for c in colours if c.level == len(curves) // 2]
    grey, want = _grey_tint(camera, look)
    x = np.linspace(0, 16384, 4097)
    linear = np.interp(grey * gf1.FULL, curve.at(x) + x * 1e-9, x)[:, None]

    def off(p):
        gain, level = [10 * p[0], 10 * p[1]], np.array(p[2:]) * LEVEL_UNIT if len(p) > 2 else (0, 0)
        out = []
        for light, t in enumerate(tables):
            rgb = np.clip(curve.at(warmed(linear * SENSOR.sum(1), gain, level, light)) / gf1.FULL, 0, 1)
            out.append(np.stack(chroma(rgb, t), -1) - want)
        return np.stack(out)
    def far(d):
        return float(255 * np.hypot(d[..., 0], d[..., 1]).mean())
    def solve(most):
        return _solve(lambda p: off(p).ravel(), np.zeros(len(most)), -np.array(most), np.array(most))
    best = np.rint(solve([GAIN_MOST] * 2))
    asked, left = far(want), far(off(best))
    if shadows:
        most = patch.LEVEL_MOST / LEVEL_UNIT
        both = solve([GAIN_MOST, GAIN_MOST, most, most])
        both = np.concatenate([np.rint(both[:2]), np.rint(both[2:] * LEVEL_UNIT) / LEVEL_UNIT])
        if (nearer := far(off(both))) < WORTH * asked and nearer < left - LEVEL_WORTH * asked:
            red, blue, *levels = both
            return Toning((int(red), int(blue)), asked, nearer, tuple(round(v * LEVEL_UNIT) for v in levels))
    if not best.any() or left > WORTH * asked:
        return Toning((0, 0), asked, asked)
    return Toning((int(best[0]), int(best[1])), asked, left)


def gains(look: Look, tone: Toning) -> tuple[int, int]:
    """Red and blue gain of the look's warmth and toning together, per mille to add."""
    return tuple(round((1000 + w) * (100 + t) / 100) - 1000 for w, t in zip(look.warmth, tone.gains))


def warmed(linear: np.ndarray, gains: tuple[int, int], levels: tuple[int, int] = (0, 0), light: int = 1) -> np.ndarray:
    """What goes into the curve when the white balance gains are changed by these, per mille, and the red and blue black
    level by these steps (`light`: 0 tungsten, 1 daylight)."""
    change = SENSOR @ np.diag([1 + gains[0] / 1000, 1, 1 + gains[1] / 1000]) @ np.linalg.inv(SENSOR)
    red, _, blue = RAW_WB[light] * RAW_STEP * LEVEL_RAW
    lift = SENSOR @ [levels[0] * red * (1 + gains[0] / 1000), 0, levels[1] * blue * (1 + gains[1] / 1000)]
    return np.clip(linear @ change.T + lift, 0, 16384)


def gains_name(look: Look, tone: Toning) -> str:
    """What `gains` stands for, for gf1.warmth_note."""
    if not any(tone.gains):
        return "its warmth or coolness"
    return "its warmth or coolness, with part of its toning," if any(look.warmth) else "part of its toning"


def flat_tint(camera: Camera, look: Look) -> tuple[int, int]:
    """One Cr, Cb of 255 for all greys, nearest to a black and white look's toning: what gf1fw's --bw-tint takes."""
    cb, cr = 255 * _grey_tint(camera, look)[1].mean(0)
    return round(cr), round(cb)


def edits(made: list[Colour]) -> str:
    """The lines `gf1fw patch --edits` reads."""
    lines = []
    for m in made:
        if m.new != m.old:
            lines.append(f"# colour, contrast {gf1.LEVELS[m.level]}, {m.light}")
            lines += [f"{at:#08x}={raw.hex()}" for at, raw, was in zip(m.at, pack(m.new), pack(m.old)) if raw != was]
    return "".join(line + "\n" for line in lines)
