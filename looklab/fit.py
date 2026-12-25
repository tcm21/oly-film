"""Fit a look to a .cube: the matrix, warmth, Highlight and Shadow, toning, contrast and saturation whose
export comes nearest to it.

The cube must take the E-P2's stock JPEG (P / Natural, sRGB) to the wanted JPEG. A matrix's rows
sum to 1, so it leaves greys alone; the warmth (white balance gains of R and B), the toning and the
Highlight and Shadow are what move greys, so they are searched too. The row-sum-constrained
least-squares fit follows fovea's `lr_fit.py` and `film_looks.py` (MIT, Josef Gajdusek; see NOTICE.md).
Needs numpy and scipy.
"""

from dataclasses import dataclass

import numpy as np
from scipy.optimize import least_squares

from . import export
from .camera import CAM, CONTRAST, SATURATION, Camera, compose, oklab, oklab_slope
from .cube import Cube, grid
from .looks import ONE, TONING_MAX, WARMTH_MAX, Look

FL_LIMIT = 0x200  # plugin/filmlook/main.c: a composed entry at or past this leaves the image stock
FIT_SIZE, REPORT_SIZE = 17, 33
CURVE_MAX = 4.0  # steps, as a look's "curve" holds them (-4..4 in tenths)
# Saturation +1 is near to what a matrix can do, was measured on one shot, and the plugin's write of
# it is only weakly confirmed: take it only if it clearly fits better (error at this share or less).
SATURATION_SHARE = 0.6
SATURATION_GAIN = 0.02  # and better by at least this much
_PENALTY = 10.0  # residual per Q7 step past the bound


class FitError(Exception):
    pass


@dataclass(frozen=True)
class Fit:
    matrix: tuple[int, ...]  # 9, Q12, as a look file holds it
    contrast: int
    saturation: int
    warmth: tuple[int, int]  # R, B: per mille of the white balance gains
    curve: dict  # "highlight", "shadow": steps, only those not 0
    toning: tuple[int, ...]  # 6 per mille: shadow R, G, B, highlight R, G, B
    mean: float  # Oklab error x100 of the look as the camera would show it
    p90: float
    grey_mean: float
    grey_max: float
    untouched: float  # the cube against no change at all
    bound: int  # the largest composed entry allowed
    runners_up: tuple  # ((mean, contrast, saturation), ...) of the other settings, best first


def bound_of(looks: list[Look], cam=CAM) -> int:
    """The largest composed entry the given looks reach: as far as the camera has been tried."""
    return max(abs(v) for x in looks for v in compose(x.matrix, cam))


def _matrix(p: np.ndarray, mono: bool) -> np.ndarray:
    """The free parameters (the off-diagonals, or R and G of one mono row) -> rows summing to 1."""
    if mono:
        return np.tile([p[0], p[1], 1 - p[0] - p[1]], (3, 1))
    m = np.zeros((3, 3))
    m[~np.eye(3, dtype=bool)] = p
    np.fill_diagonal(m, 1 - m.sum(1))
    return m


def q12(m: np.ndarray) -> tuple[int, ...]:
    """Q12 with rows summing to exactly 4096; the rounding goes into each row's largest entry."""
    q = np.rint(m * ONE).astype(int)
    for r in range(3):
        q[r, np.argmax(np.abs(q[r]))] += ONE - q[r].sum()
    return tuple(int(v) for v in q.ravel())


def look_of(matrix: tuple[int, ...], contrast: int, saturation: int, ident="fit", label="Fit",
            tag="FIT", menu="FIT", warmth=(0, 0), curve=None, toning=(0,) * 6) -> Look:
    return Look(ident, label, tag, menu, tuple(matrix), {"contrast": contrast, "saturation": saturation},
                dict(curve or {}), (0, 0), 0, None, 0, 0, 0, tuple(toning), None, tuple(warmth))


def _errors(got: np.ndarray, want: np.ndarray) -> np.ndarray:
    return np.linalg.norm(oklab(got) - oklab(want), axis=-1) * 100


def fit(camera: Camera, cube: Cube, bound: int, cam=CAM) -> Fit:
    x = grid(FIT_SIZE).reshape(-1, 3)
    linear = camera.linear(x)
    stock = camera.render(linear)
    # at the edges of sRGB the model clips and cannot be run backwards well: leave those out
    keep = np.abs(stock - x).max(1) <= 1 / 255
    x, linear, stock = x[keep], linear[keep], stock[keep]
    want = cube.apply(x)
    want_lab = oklab(want)
    mono = bool(np.ptp(cube.apply(grid(FIT_SIZE)), axis=-1).max() < 1.5 / 255)
    cam_q7 = np.reshape(cam, (3, 3)).astype(float)
    cam_inv = np.linalg.inv(cam_q7)

    xs, ys = grid(REPORT_SIZE).reshape(-1, 3), cube.apply(grid(REPORT_SIZE)).reshape(-1, 3)
    greys = np.repeat(np.linspace(0, 1, REPORT_SIZE)[:, None], 3, 1)
    nm = 2 if mono else 6  # matrix parameters; then warmth R, B, Highlight, Shadow, then 6 toning

    def parts(p: np.ndarray):
        """The parameters -> the matrix's change on linear RGB (as camera.look), the curve, the toning."""
        m = _matrix(p[:nm], mono)
        gains = np.diag([1 + p[nm], 1.0, 1 + p[nm + 1]])
        change = m @ cam_q7 @ gains @ cam_inv  # change_of: compose, then the gains, then the camera's inverse
        curve = {"highlight": p[nm + 2], "shadow": p[nm + 3]}
        return change, curve, list(p[nm + 4:nm + 10] * 1000)

    def solve(contrast: int, saturation: int):
        def residuals(p):
            change, curve, tint = parts(p)
            got = camera.render(linear @ change.T, contrast, saturation, curve, tint)
            if not mono:  # as export.render: the model's no-look error is taken out
                got = np.clip(x + got - stock, 0, 1)
            over = np.maximum(np.abs(_matrix(p[:nm], mono) @ cam_q7) - bound, 0).ravel()
            return np.concatenate([((oklab(got) - want_lab) * 100).ravel() / np.sqrt(len(x)),
                                   _PENALTY * over])

        def jacobian(p):
            """The residuals' derivatives, a column for each parameter. By differences they take 16 runs of the model."""
            m = _matrix(p[:nm], mono)
            change, curve, tint = parts(p)
            got, by_tone, by_curve, tone_by_linear, tone_by_tint = camera.render_slopes(
                linear @ change.T, contrast, saturation, curve, tint)
            if not mono:
                got = x + got - stock
                inside = ((got > 0) & (got < 1))[..., None]
                by_tone, by_curve, got = by_tone * inside, by_curve * inside, np.clip(got, 0, 1)
            slope = oklab_slope(got) * (100 / np.sqrt(len(x)))
            by_tone, by_curve = slope @ by_tone, slope @ by_curve
            by_linear = by_tone * tone_by_linear[:, None]
            before = linear @ (cam_q7 @ np.diag([1 + p[nm], 1.0, 1 + p[nm + 1]]) @ cam_inv).T  # what the look's matrix gets
            balanced, warmed = linear @ cam_inv.T, m @ cam_q7
            if mono:
                columns = [by_linear.sum(2) * (before[:, k] - before[:, 2])[:, None] for k in (0, 1)]
                steps = [np.tile(row, (3, 1)) for row in ([1.0, 0, -1], [0, 1.0, -1])]
            else:
                free = np.argwhere(~np.eye(3, dtype=bool))  # in _matrix's order: row r, entry k against the diagonal
                columns = [by_linear[:, :, r] * (before[:, k] - before[:, r])[:, None] for r, k in free]
                steps = [np.outer(np.eye(3)[r], np.eye(3)[k] - np.eye(3)[r]) for r, k in free]
            columns += [by_linear @ warmed[:, k] * balanced[:, k][:, None] for k in (0, 2)]
            columns += [by_curve[..., k] for k in (0, 1)]
            columns += [by_tone[:, :, c] * part[:, c][:, None] for part in tone_by_tint for c in range(3)]
            composed = m @ cam_q7
            over = np.where(np.abs(composed) > bound, np.sign(composed), 0) * _PENALTY
            penalty = np.zeros((9, len(p)))
            penalty[:, :nm] = np.stack([(over * (step @ cam_q7)).ravel() for step in steps], 1)
            return np.concatenate([np.stack([c.ravel() for c in columns], 1), penalty])

        start = np.concatenate([[0.3, 0.6] if mono else np.zeros(6), np.zeros(4 + 6)])
        lower = np.concatenate([np.full(nm, -np.inf), [-WARMTH_MAX / 1000] * 2, [-CURVE_MAX] * 2,
                                [-TONING_MAX / 1000] * 6])
        upper = np.concatenate([np.full(nm, np.inf), [WARMTH_MAX / 1000] * 2, [CURVE_MAX] * 2,
                                [TONING_MAX / 1000] * 6])
        p = least_squares(residuals, start, jac=jacobian, bounds=(lower, upper), max_nfev=100).x
        # the look holds whole units: round the warmth, the curve (tenths) and the toning
        warmth = tuple(int(v) for v in np.clip(np.rint(p[nm:nm + 2] * 1000), -WARMTH_MAX, WARMTH_MAX))
        steps = [int(np.clip(np.rint(v * 10), -10 * CURVE_MAX, 10 * CURVE_MAX)) for v in p[nm + 2:nm + 4]]
        curve = {k: v / 10 for k, v in zip(("highlight", "shadow"), steps) if v}
        toning = tuple(int(np.clip(np.rint(v * 1000), -TONING_MAX, TONING_MAX)) for v in p[nm + 4:nm + 10])
        # the matrix: rounding can step just past the bound: pull towards no change until it does not
        m = _matrix(p[:nm], mono)
        unit = np.tile([0.3, 0.6, 0.1], (3, 1)) if mono else np.eye(3)
        for _ in range(1000):
            if max(map(abs, compose(q12(m), cam))) <= bound:
                break
            m = unit + (m - unit) * 0.998
        matrix = q12(m)
        if max(map(abs, compose(matrix, cam))) >= FL_LIMIT:
            raise FitError("no matrix within the camera's range comes near this cube")
        look = look_of(matrix, contrast, saturation, warmth=warmth, curve=curve, toning=toning)
        return float(_errors(export.render(camera, look, xs), ys).mean()), contrast, saturation, look

    # mono looks have no colour for the saturation to act on
    tried = sorted((solve(c, s) for c in CONTRAST for s in SATURATION if not (mono and s)),
                   key=lambda r: (r[0], abs(r[1]), r[2]))
    best = tried[0]
    if best[2]:
        plain = next(r for r in tried if not r[2])
        if not (best[0] <= SATURATION_SHARE * plain[0] and plain[0] - best[0] >= SATURATION_GAIN):
            best = plain
    _, contrast, saturation, look = best
    error = _errors(export.render(camera, look, xs), ys)
    grey = _errors(export.render(camera, look, greys), cube.apply(greys))
    return Fit(look.matrix, contrast, saturation, look.warmth, dict(look.curve), look.toning,
               float(error.mean()), float(np.percentile(error, 90)), float(grey.mean()), float(grey.max()),
               float(_errors(xs, ys).mean()), bound,
               tuple((r[0], r[1], r[2]) for r in tried if r is not best))


def warnings(cube: Cube) -> list[str]:
    out = []
    if cube.domain_min != (0.0,) * 3 or cube.domain_max != (1.0,) * 3:
        out.append("its domain is not 0..1: the fit expects a cube made for sRGB JPEGs")
    mid = cube.apply([0.5, 0.5, 0.5])
    if np.abs(mid - 0.5).max() > 0.12:
        out.append("it moves mid-grey a lot: was it made for log or other video footage?")
    return out


def names(text: str) -> tuple[str, str, str]:
    """(label, tag, menu name) from a cube's title or file name, in the camera's characters."""
    clean = "".join(c for c in text if c.isascii() and (c.isalnum() or c in " -.<>%/")).strip()
    clean = clean.removeprefix("E-P2 ").strip()
    short = "".join(c for c in clean.upper() if c.isalnum())
    return clean[:14].strip(), short[:4], clean.upper()[:7].strip()
