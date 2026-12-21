"""Lightroom profiles: a .xmp with a `crs:RGBTable`, which holds a 3D table exactly.

The table is a header (1, 1, 3, N), N^3 differences from no change in uint16 (R slowest, B fastest),
and a footer (primaries, gamma, gamut, lowest and highest Amount); it is stored with a length prefix,
zlib and Adobe's base85 under the MD5 of the plain bytes. The layout follows pf3-converter and
CUBE-to-XMP (both MIT; see NOTICE.md) and was checked against the profiles Lightroom Classic ships.
Slider settings in a .xmp are not read: only Adobe's software knows what they do.
"""

import hashlib
import re
import struct
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path
from xml.sax.saxutils import escape

import numpy as np

from .cube import Cube, grid

ALPHABET = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-:+=^!/*?`'|()[]{}@%$#"
SIZE = 32  # the largest table Lightroom's own format takes
GROUP = "E-P2 film"
CRS = "{http://ns.adobe.com/camera-raw-settings/1.0/}"
SRGB = (0, 1)  # (primaries, gamma)
_MOST = 16 + 6 * 65**3 + 64


class XmpError(Exception):
    pass


def encode85(data: bytes) -> str:
    """Little-endian groups of 4 bytes as 5 characters, lowest digit first; n last bytes as n + 1."""
    out = []
    for i in range(0, len(data), 4):
        part = data[i:i + 4]
        value = int.from_bytes(part, "little")
        for _ in range(len(part) + 1):
            out.append(ALPHABET[value % 85])
            value //= 85
    return "".join(out)


def decode85(text: str) -> bytes:
    text = "".join(text.split())
    digit = {c: k for k, c in enumerate(ALPHABET)}
    out = bytearray()
    for i in range(0, len(text), 5):
        part = text[i:i + 5]
        if len(part) == 1 or any(c not in digit for c in part):
            raise XmpError("the table's text is damaged")
        value = sum(digit[c] * 85**k for k, c in enumerate(part))
        if value >= 1 << 8 * (len(part) - 1):
            raise XmpError("the table's text is damaged")
        out += value.to_bytes(len(part) - 1, "little")
    return bytes(out)


def _baseline(n: int) -> np.ndarray:
    """No change, on the 16-bit scale, shape [n, n, n, 3] indexed [r, g, b]."""
    step = (np.arange(n) * 0xFFFF + n // 2) // (n - 1)
    return np.stack(np.meshgrid(step, step, step, indexing="ij"), axis=-1)


def block(table, space=SRGB, amount=(0.0, 2.0)) -> bytes:
    n = table.shape[0]
    values = np.rint(np.clip(table, 0, 1) * 0xFFFF).astype(np.int64)
    delta = ((values - _baseline(n)) & 0xFFFF).astype("<u2")
    return (struct.pack("<4I", 1, 1, 3, n) + delta.tobytes()
            + struct.pack("<3I2d", space[0], space[1], 0, *amount))


def unblock(data: bytes) -> tuple[np.ndarray, int, int]:
    """(the table [r, g, b, channel] in its own colour space, primaries, gamma)."""
    if len(data) < 16:
        raise XmpError("the table is cut off")
    _, _, dims, n = struct.unpack_from("<4I", data)
    if dims != 3 or not 2 <= n <= 65 or len(data) < 44 + 6 * n**3:
        raise XmpError("not a 3D table this can read")
    delta = np.frombuffer(data, "<u2", 3 * n**3, 16).reshape(n, n, n, 3).astype(np.int64)
    primaries, gamma = struct.unpack_from("<2I", data, 16 + 6 * n**3)
    return ((delta + _baseline(n)) & 0xFFFF) / 0xFFFF, primaries, gamma


def pack(data: bytes) -> str:
    return encode85(struct.pack("<I", len(data)) + zlib.compress(data, 9))


def unpack(text: str) -> bytes:
    raw = decode85(text)
    if len(raw) < 4:
        raise XmpError("the table is cut off")
    size = struct.unpack_from("<I", raw)[0]
    z = zlib.decompressobj()
    try:
        data = z.decompress(raw[4:], _MOST)
    except zlib.error as e:
        raise XmpError("the table's data is damaged") from e
    if not z.eof or len(data) != size:
        raise XmpError("the table's data is damaged")
    return data


def profile(table, name: str, description: str = "", group: str = GROUP, base: str = "") -> str:
    """A profile's .xmp text. `table` is [r, g, b, channel], sRGB in and out, 0..1. `base` names the camera
    profile Lightroom develops a RAW with first, such as "Camera Natural"; without one it picks its own."""
    if table.shape[0] > SIZE:
        raise XmpError(f"a profile's table has at most {SIZE} points a side")
    data = block(table)
    ident = hashlib.md5(data).hexdigest().upper()
    # by name and group alone: Lightroom knows a profile by it, so a new export replaces the old one
    uuid = hashlib.md5(f"{group}/{name}".encode()).hexdigest().upper()
    fields = {"PresetType": "Look", "Cluster": "", "UUID": uuid, "SupportsAmount": "True",
              "SupportsColor": "True", "SupportsMonochrome": "True", "SupportsHighDynamicRange": "True",
              "SupportsNormalDynamicRange": "True", "SupportsSceneReferred": "True",
              "SupportsOutputReferred": "True", "CameraModelRestriction": "", "Copyright": "",
              "ContactInfo": "", "Version": "11.3", "ProcessVersion": "11.0",
              "ConvertToGrayscale": "False", "RGBTable": ident, f"Table_{ident}": pack(data),
              "HasSettings": "True"}
    if base:
        fields["CameraProfile"] = escape(base, {'"': "&quot;"})
    # the alphabet has no &, <, > or ", so the table goes into an attribute as it is
    attributes = "".join(f'\n   crs:{k}="{v}"' for k, v in fields.items())
    texts = {"Name": name, "ShortName": "", "SortName": "", "Group": group, "Description": description}
    elements = "".join(f'\n   <crs:{k}>\n    <rdf:Alt>\n     <rdf:li xml:lang="x-default">{escape(v)}</rdf:li>'
                       f'\n    </rdf:Alt>\n   </crs:{k}>' for k, v in texts.items())
    return ('<x:xmpmeta xmlns:x="adobe:ns:meta/">\n'
            ' <rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#">\n'
            '  <rdf:Description rdf:about=""\n'
            '    xmlns:crs="http://ns.adobe.com/camera-raw-settings/1.0/"'
            f'{attributes}>{elements}\n'
            '  </rdf:Description>\n </rdf:RDF>\n</x:xmpmeta>\n')


# --- reading: the table's colour space -> sRGB -------------------------------------------------

_D65 = (0.3127, 0.3290)
_D50 = (0.3457, 0.3585)
_PRIMARIES = {0: (((0.64, 0.33), (0.30, 0.60), (0.15, 0.06)), _D65),      # sRGB
              1: (((0.64, 0.33), (0.21, 0.71), (0.15, 0.06)), _D65),      # Adobe RGB
              2: (((0.7347, 0.2653), (0.1596, 0.8404), (0.0366, 0.0001)), _D50),  # ProPhoto
              3: (((0.680, 0.320), (0.265, 0.690), (0.150, 0.060)), _D65),  # Display P3
              4: (((0.708, 0.292), (0.170, 0.797), (0.131, 0.046)), _D65)}  # Rec. 2020
_BRADFORD = np.array([[0.8951, 0.2664, -0.1614], [-0.7502, 1.7135, 0.0367], [0.0389, -0.0685, 1.0296]])


def _xyz(xy) -> np.ndarray:
    return np.array([xy[0] / xy[1], 1.0, (1 - xy[0] - xy[1]) / xy[1]])


def _to_xyz_d65(primaries: int) -> np.ndarray:
    corners, white = _PRIMARIES[primaries]
    m = np.stack([_xyz(c) for c in corners], axis=1)
    m = m * np.linalg.solve(m, _xyz(white))
    if white == _D65:
        return m
    gain = (_BRADFORD @ _xyz(_D65)) / (_BRADFORD @ _xyz(white))
    return np.linalg.inv(_BRADFORD) @ np.diag(gain) @ _BRADFORD @ m


def _encode(linear, gamma: int):
    x = np.clip(linear, 0, 1)
    if gamma == 0:
        return x
    if gamma == 1:
        return np.where(x <= 0.0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - 0.055)
    if gamma == 4:
        return np.where(x < 0.018053968, 4.5 * x, 1.09929682 * x ** 0.45 - 0.09929682)
    return x ** (1 / {2: 1.8, 3: 2.2}[gamma])


def _decode(code, gamma: int):
    x = np.clip(code, 0, 1)
    if gamma == 0:
        return x
    if gamma == 1:
        return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)
    if gamma == 4:
        return np.where(x < 0.081242858, x / 4.5, ((x + 0.09929682) / 1.09929682) ** (1 / 0.45))
    return x ** {2: 1.8, 3: 2.2}[gamma]


def to_srgb(table, primaries: int, gamma: int, size: int = 33) -> Cube:
    """The table as a cube that takes sRGB to sRGB."""
    if primaries not in _PRIMARIES or gamma not in range(5):
        raise XmpError(f"the table's colour space ({primaries}, {gamma}) is not one of the five known")
    if (primaries, gamma) == SRGB:
        return Cube(np.array(table, dtype=float))
    change = np.linalg.inv(_to_xyz_d65(primaries)) @ _to_xyz_d65(0)
    inside = _encode(_decode(grid(size), 1) @ change.T, gamma)
    out = _decode(Cube(np.array(table, dtype=float)).apply(inside), gamma) @ np.linalg.inv(change).T
    return Cube(_encode(out, 1))


# Settings that change the picture when they are not 0; a profile may carry them beside its table.
_SLIDERS = re.compile(r"Exposure2012|Contrast2012|Highlights2012|Shadows2012|Whites2012|Blacks2012|Saturation"
                      r"|Vibrance|Clarity2012|Parametric(Shadows|Darks|Lights|Highlights)"
                      r"|(Hue|Saturation|Luminance)Adjustment\w+|SplitToning\w+Saturation")


def read(path: Path) -> tuple[Cube, list[str]]:
    """(the profile's table as an sRGB cube, what of the file it leaves out)."""
    try:
        root = ET.fromstring(Path(path).read_bytes())
    except ET.ParseError as e:
        raise XmpError(f"{path}: not an .xmp file: {e}") from e
    fields = {}
    for element in root.iter():
        for key, value in element.attrib.items():
            if key.startswith(CRS):
                fields.setdefault(key.removeprefix(CRS), value)
    ident = fields.get("RGBTable", "")
    text = fields.get(f"Table_{ident}")
    if not text:
        raise XmpError(f"{path}: no table in it. A slider preset cannot be read: only Adobe's software "
                       "knows what its settings do.")
    table, primaries, gamma = unblock(unpack(text))
    cube = to_srgb(table, primaries, gamma)
    title = root.find(f".//{CRS}Name//{{http://www.w3.org/1999/02/22-rdf-syntax-ns#}}li")
    cube = Cube(cube.table, (title.text or "") if title is not None else "")

    def moved(value: str) -> bool:
        try:
            return float(value) != 0
        except ValueError:
            return False

    left = sorted(k for k, v in fields.items() if _SLIDERS.fullmatch(k) and moved(v))
    if fields.get("ToneCurveName2012", "Linear") != "Linear":
        left.append("tone curve")
    return cube, ([f"it also sets {', '.join(left)}, which are not read"] if left else [])
