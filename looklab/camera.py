"""A model of the E-P2's still JPEG, to predict a look from a stock JPEG.

The model follows fovea `sdk/projects/main/tools/lr_fit.py` (MIT, Josef Gajdusek; see NOTICE.md),
which is written for the E-PL3, with the E-P2's own curves, matrix and chroma gains::

    linear RGB after the camera's matrix
      -> the R, G, B gamma curve G
      -> the look's toning, per channel (plugin/filmlook/toning.c)
      -> the contrast curve, on brightness (Y of YCbCr, BT.601) only
      -> the look's Highlight and Shadow, on the same brightness (plugin/filmlook/tonecurve.c)
      -> Cb and Cr gains, times the saturation setting's factor
      -> JPEG

A stock JPEG is run backwards through this to get its linear RGB. A look then changes the matrix,
composed and rounded as the plugin does it (plugin/filmlook/main.c fl_compose), the white balance
gains of R and B (the look's warmth), and for some looks the contrast curve, Highlight and Shadow or
the saturation. The toning comes before the contrast curve (camera test 58). Sharpness and the noise filter are not modelled.

The curves are read from the stock image when the model is made; none is stored here. Which curve
is which was measured on Dec 15, 2026 by fitting camera JPEGs (P / Natural, gradation Normal).
G and contrast -1, 0 and +2 were fitted first; -2 and +1, as the firmware's pointer table at
0x6F36A7F8 lists them, were then confirmed on a second set of photos.

Values are RGB in 0..1, shape (..., 3). Needs numpy (`uv run` installs it).
"""

import struct

import numpy as np

from olyfw import container, image

from .looks import Look

B = 0x6F181420  # run address of block 0, the main code
CURVES = 0x6F305888  # 56 curves of 256 u16 (10 bit), 0x200 apart
CURVE_N = 56
GAMMA = 6  # curves 10 and 14 are the same table, curve 2 nearly so
CONTRAST = {-2: 37, -1: 38, 0: 27, 1: 39, 2: 40}
# Cb, Cr: from a one-off fit of the RAW files to the stock JPEGs; the JPEG pairs constrain them weakly
CHROMA_GAIN = (1.03, 1.11)
# what the saturation setting multiplies both gains by. +1: one stock shot developed again with it
# (Dec 15). -2, -1 and +2: card looks with that saturation against a look with 0, whole-frame chroma
# (camera test of Dec 21, `04-camera-tests.md`: 0.81, 0.90, 1.10, 1.21; +1 keeps the stock-shot value).
SATURATION = {-2: 0.81, -1: 0.90, 0: 1.0, 1: 1.09, 2: 1.21}
# The camera's P / Natural matrix (Q7, rows sum to 128) as recorded in the photos of Dec 15. It
# moves a little with the white balance.
CAM = (166, -26, -12, -16, 168, -24, -1, -36, 165)
Y601 = np.array([0.299, 0.587, 0.114])
_X = np.linspace(0, 1, 256)


def compose(look_q12, cam_q7) -> list[int]:
    """The Q7 matrix the camera gets for a look at full strength: plugin/filmlook/main.c
    fl_compose."""
    def q12(a: int) -> int:
        return (abs(a) + 2048) // 4096 * (1 if a >= 0 else -1)

    cam = [list(cam_q7[3 * r:3 * r + 3]) for r in range(3)]
    out = []
    for r in range(3):
        row = look_q12[3 * r:3 * r + 3]
        want = q12(sum(row[k] * sum(cam[k]) for k in range(3)))
        v = [q12(sum(row[k] * cam[k][c] for k in range(3))) for c in range(3)]
        big = 0
        for c in range(1, 3):
            if abs(v[c]) > abs(v[big]):
                big = c
        v[big] += want - sum(v)
        if r != 1 and big != 1 and v[1] & 1:  # m1, m7: down to even
            v[1] -= 1
            v[big] += 1
        out += v
    return out


def change_of(look_q12, cam_q7, warmth=(0, 0)) -> np.ndarray:
    """The 3 x 3 that takes the linear RGB of a shot (after its camera matrix `cam_q7`) to that of the
    same shot with a look. The plugin scales the white balance gains of R and B by 1 + v / 1000
    (`warmth`) before the camera's matrix M, so the shot's linear RGB goes through M' D M^-1."""
    gains = np.diag([1 + warmth[0] / 1000, 1, 1 + warmth[1] / 1000])
    return np.reshape(compose(look_q12, cam_q7), (3, 3)) @ gains @ np.linalg.inv(np.reshape(cam_q7, (3, 3)))


def highlight_shadow(y, curve: dict):
    """A look's "curve" on brightness 0..1: Highlight + lifts the upper tones, Shadow + darkens the
    lower ones, 3 % of full scale a step (fovea's formula; see NOTICE.md)."""
    high, low = curve.get("highlight", 0), curve.get("shadow", 0)
    return np.clip(y + 0.03 * 27 / 4 * y * (1 - y) * (high * y - low * (1 - y)), 0, 1)


def toning(rgb, offsets):
    """A look's "toning" on the gamma curve's output 0..1, per channel: shadow R, G, B then highlight
    R, G, B in per mille of full scale (fovea's formula; see NOTICE.md)."""
    low, high = np.array(offsets[:3]) / 1000, np.array(offsets[3:]) / 1000
    lo, hi = 27 / 4 * rgb * (1 - rgb) ** 2, 27 / 4 * rgb * rgb * (1 - rgb)
    return np.clip(rgb + low * lo + high * hi, 0, 1)


def ycc(rgb):
    y = rgb @ Y601
    return y, (rgb[..., 2] - y) / 1.772, (rgb[..., 0] - y) / 1.402


def from_ycc(y, cb, cr):
    r, b = y + 1.402 * cr, y + 1.772 * cb
    return np.stack([r, (y - 0.299 * r - 0.114 * b) / 0.587, b], -1)


_LMS = np.array([[0.4122214708, 0.5363325363, 0.0514459929],
                 [0.2119034982, 0.6806995451, 0.1073969566],
                 [0.0883024619, 0.2817188376, 0.6299787005]])
_LAB = np.array([[0.2104542553, 0.7936177850, -0.0040720468],
                 [1.9779984951, -2.4285922050, 0.4505937099],
                 [0.0259040371, 0.7827717662, -0.8086757660]])


def oklab(rgb):
    """Oklab of sRGB values."""
    lin = np.where(rgb <= 0.04045, rgb / 12.92, ((np.clip(rgb, 0, None) + 0.055) / 1.055) ** 2.4)
    return np.cbrt(lin @ _LMS.T) @ _LAB.T


def oklab_slope(rgb):
    """The derivatives of oklab at sRGB values (n, 3): (n, 3 of Oklab, 3 of RGB). 0 at black, where there are none."""
    up = (np.clip(rgb, 0, None) + 0.055) / 1.055
    power = up ** 1.4
    lin = np.where(rgb <= 0.04045, rgb / 12.92, power * up)
    root = np.cbrt(lin @ _LMS.T)
    by_lms = np.divide(1, 3 * root ** 2, out=np.zeros_like(root), where=root != 0)
    return (_LAB * by_lms[:, None]) @ _LMS * np.where(rgb <= 0.04045, 1 / 12.92, 2.4 / 1.055 * power)[:, None]


class Camera:
    def __init__(self, curves):
        """`curves`: the 56 tables, each 256 values in 0..1 that never fall."""
        self.curves = [np.asarray(c, float) for c in curves]

    @classmethod
    def from_stock(cls, stock_bin: bytes) -> "Camera":
        if image.sha256(stock_bin) != image.STOCK_SHA256:
            raise ValueError("not the stock E-P2 1.3 image (OLY_E_070_1302_0000_0000.BIN)")
        body = container.unpack(stock_bin).blocks[0].body
        return cls([np.array(struct.unpack_from("<256H", body, CURVES - B + 0x200 * i)) / 1023
                    for i in range(CURVE_N)])

    def _forward(self, n: int, x):
        return np.interp(np.clip(x, 0, 1), _X, self.curves[n])

    def _backward(self, n: int, v):
        # the added slope makes flat stretches invertible
        return np.interp(v, self.curves[n] + _X * 1e-9, _X)

    def linear(self, jpeg, contrast: int = 0, saturation: int = 0):
        """A stock JPEG's pixels -> linear RGB after the camera's matrix."""
        more = SATURATION.get(saturation, 1.0)
        y, cb, cr = ycc(jpeg)
        y, cb, cr = ycc(np.clip(from_ycc(y, cb / (CHROMA_GAIN[0] * more), cr / (CHROMA_GAIN[1] * more)), 0, 1))
        return self._backward(GAMMA, np.clip(from_ycc(self._backward(CONTRAST[contrast], y), cb, cr), 0, 1))

    def render(self, linear, contrast: int = 0, saturation: int = 0, curve: dict | None = None,
               tint=None):
        """Linear RGB after the matrix -> the JPEG."""
        more = SATURATION.get(saturation, 1.0)
        rgb = self._forward(GAMMA, linear)
        y, cb, cr = ycc(toning(rgb, tint) if tint and any(tint) else rgb)
        y = self._forward(CONTRAST[contrast], y)
        if curve:
            y = highlight_shadow(y, curve)
        return np.clip(from_ycc(y, cb * CHROMA_GAIN[0] * more, cr * CHROMA_GAIN[1] * more), 0, 1)

    def _slope(self, n: int, x):
        """The slope of curve n at x, 0 where it is clipped."""
        at = np.clip((x * 255).astype(int), 0, 254)
        return np.where((x > 0) & (x < 1), (np.diff(self.curves[n]) * 255)[at], 0)

    def render_slopes(self, linear, contrast: int, saturation: int, curve: dict, tint):
        """`render` with its derivatives, for a fit; `linear` is (n, 3). Returns the JPEG; its derivatives by the toned RGB
        (n, 3, 3) and by Highlight and Shadow (n, 3, 2); those of the toned RGB by `linear`, and by the toning's
        shadow and highlight offsets as shares of full scale (each (n, 3): a channel depends on itself only)."""
        more = SATURATION.get(saturation, 1.0)
        rgb = self._forward(GAMMA, linear)
        low, high = np.array(tint[:3]) / 1000, np.array(tint[3:]) / 1000
        by_low, by_high = 27 / 4 * rgb * (1 - rgb) ** 2, 27 / 4 * rgb * rgb * (1 - rgb)
        toned = rgb + low * by_low + high * by_high
        free = (toned >= 0) & (toned <= 1)
        by_rgb = 1 + 27 / 4 * (low * (1 - 4 * rgb + 3 * rgb * rgb) + high * (2 * rgb - 3 * rgb * rgb))
        y0, cb, cr = ycc(np.clip(toned, 0, 1))
        y = self._forward(CONTRAST[contrast], y0)
        up, down, k = curve["highlight"], curve["shadow"], 0.03 * 27 / 4
        bend, tilt = y * (1 - y), up * y - down * (1 - y)
        bent = y + k * bend * tilt
        inside = (bent >= 0) & (bent <= 1)
        by_y = inside * (1 + k * ((1 - 2 * y) * tilt + bend * (up + down))) * self._slope(CONTRAST[contrast], y0)
        # brightness goes to R, G and B alike; the colour differences stay as the toned RGB has them
        colour = np.stack([from_ycc(0.0, b * CHROMA_GAIN[0] * more, r * CHROMA_GAIN[1] * more)
                           for _, b, r in map(ycc, np.eye(3))], 1)
        jpeg = from_ycc(np.clip(bent, 0, 1), cb * CHROMA_GAIN[0] * more, cr * CHROMA_GAIN[1] * more)
        shown = (jpeg >= 0) & (jpeg <= 1)
        by_toned = shown[..., None] * (by_y[:, None, None] * Y601 + colour)
        by_curve = shown[..., None] * (inside * k * bend)[:, None, None] * np.stack([y, y - 1], -1)[:, None]
        return (np.clip(jpeg, 0, 1), by_toned, by_curve, free * by_rgb * self._slope(GAMMA, linear),
                (free * by_low, free * by_high))

    def look(self, jpeg, look: Look, cam=CAM, contrast: int = 0, saturation: int = 0, developed=None):
        """The JPEG the camera gives with `look`, from the stock JPEG of the same shot. `cam` is
        the camera's Q7 matrix, `contrast` and `saturation` its picture mode settings for that
        shot, and `developed` (contrast, saturation) those it developed the look's JPEG with, if
        they were not the same. The look's own fields come before either."""
        change = change_of(look.matrix, cam, look.warmth)
        other = developed or (contrast, saturation)
        return self.render(self.linear(jpeg, contrast, saturation) @ change.T,
                           look.picture.get("contrast", other[0]), look.picture.get("saturation", other[1]),
                           look.curve, look.toning)
