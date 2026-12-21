"""Look files: one JSON file per look in looks/, and their order in looks/index.json.

A file's name is the look's id (what FILMFX.CFG holds). It stores the values the camera gets, so
nothing is recomputed from recipes. Only "label", "tag", "menu" and "matrix" are required::

    "label"         at most 14 characters: the name on screen
    "tag"           at most 4 characters
    "menu"          at most 7 characters: the name in the FILM LOOK row (8 was cut off there)
    "matrix"        3 rows of 3 integers, Q12 (4096 = 1.0), each row summing to 4096; applied to
                    the camera's linear RGB after its own colour matrix
    "picture"       "sharpness", "contrast", "saturation" (-2..2) and "noise_filter" ("off");
                    a field left out stays the camera's
    "curve"         "highlight", "shadow": Fuji steps -4..4 in tenths
    "wb_shift"      [R, B] in recipe steps
    "warmth"        [R, B] -300..300: the camera's R and B white balance gains times 1 + v / 1000, applied
                    by the plugin (camera test 40: [38, 40] is what G-M G-2 does)
    "grain"         {"level": 0..3, "size": "fine" or "coarse"}
    "halation"      0..3
    "color_chrome"  {"effect": 0..2, "fx_blue": 0..2, or "in_matrix"}
    "toning"        "shadow", "highlight": [R, G, B] per mille offsets
    "maps"          "r", "g", "b", "y": 65 rising 10-bit values each (not with curve, color_chrome
                    or toning, which they already hold)

The plugin uses only the matrix, the label, the menu name, the warmth, the curve and the picture
fields but the noise filter. The rest is in the generated header for later.
"""

import json
from dataclasses import dataclass
from pathlib import Path

LOOKS_DIR = Path(__file__).resolve().parents[1] / "looks"
INDEX = "index.json"

ONE = 4096
MAP_N = 65
MAP_CHANNELS = "rgby"
TONES = ("sharpness", "contrast", "saturation", "noise_filter")  # the header's order
CURVES = ("highlight", "shadow")
PARTS = ("shadow", "highlight")  # toning
GRAIN_SIZES = ("fine", "coarse")
FX_BLUE_IN_MATRIX = "in_matrix"
WARMTH_MAX = 300
TONING_MAX = 100  # per mille, each of the six
KEYS = ("label", "tag", "menu", "matrix", "picture", "curve", "wb_shift", "warmth", "grain", "halation",
        "color_chrome", "toning", "maps")


class LookError(Exception):
    pass


@dataclass(frozen=True)
class Look:
    id: str
    label: str
    tag: str
    menu: str
    matrix: tuple[int, ...]  # 9, row major
    picture: dict
    curve: dict
    wb_shift: tuple[int, int]
    grain_level: int
    grain_size: str | None
    halation: int
    cce: int
    fx_blue: int | str
    toning: tuple[int, ...]  # 6: shadow R, G, B, highlight R, G, B
    maps: dict | None
    warmth: tuple[int, int] = (0, 0)  # R, B: per mille of the white balance gains


def _need(ok: bool, what: str) -> None:
    if not ok:
        raise LookError(what)


def _int(v, lo: int, hi: int, what: str) -> int:
    _need(type(v) is int and lo <= v <= hi, f"{what}: {v!r} is not an integer {lo}..{hi}")
    return v


def _list(v, n: int, what: str) -> list:
    _need(isinstance(v, list) and len(v) == n, f"{what}: not a list of {n}")
    return v


def _object(v, keys: tuple, what: str) -> dict:
    _need(isinstance(v, dict), f"{what}: not an object")
    unknown = sorted(set(v) - set(keys))
    _need(not unknown, f"{what}: unknown key {', '.join(unknown)}")
    return v


def _text(v, most: int, what: str) -> str:
    # goes into a C string literal as it is
    _need(isinstance(v, str) and len(v) <= most and v.isascii() and v.isprintable()
          and not set(v) & set('"\\'), f"{what}: {v!r} is not at most {most} plain ASCII characters")
    return v


def parse(ident: str, data: dict) -> Look:
    """Check one look file's content; `ident` is the file's name without .json."""
    _text(ident, 14, f"{ident}: id")
    _need(ident.replace("_", "").isalnum(), f"{ident}: id must be letters, digits and _")
    _object(data, KEYS, ident)
    missing = [k for k in ("label", "tag", "menu", "matrix") if k not in data]
    _need(not missing, f"{ident}: no {', '.join(missing)}")

    rows = [_list(r, 3, f"{ident}: matrix row") for r in _list(data["matrix"], 3, f"{ident}: matrix")]
    for r in rows:
        for v in r:
            _int(v, -0x8000, 0x7FFF, f"{ident}: matrix")
        _need(sum(r) == ONE, f"{ident}: matrix row {r} sums to {sum(r)}, not {ONE}")

    picture = _object(data.get("picture", {}), TONES, f"{ident}: picture")
    for k, v in picture.items():
        if k == "noise_filter":
            _need(v == "off", f'{ident}: noise_filter: only "off" is known')
        else:
            _int(v, -2, 2, f"{ident}: {k}")

    curve = _object(data.get("curve", {}), CURVES, f"{ident}: curve")
    for k, v in curve.items():
        _need(type(v) in (int, float) and -4 <= v <= 4 and abs(10 * v - round(10 * v)) < 1e-9,
              f"{ident}: {k}: {v!r} is not -4..4 in tenths")

    shift = _list(data.get("wb_shift", [0, 0]), 2, f"{ident}: wb_shift")
    for v in shift:
        _int(v, -128, 127, f"{ident}: wb_shift")

    warmth = _list(data.get("warmth", [0, 0]), 2, f"{ident}: warmth")
    for v in warmth:
        _int(v, -WARMTH_MAX, WARMTH_MAX, f"{ident}: warmth")

    grain = _object(data.get("grain", {}), ("level", "size"), f"{ident}: grain")
    level = _int(grain.get("level", 0), 0, 3, f"{ident}: grain level")
    size = grain.get("size")
    _need(size is None or size in GRAIN_SIZES, f"{ident}: grain size: {size!r}")

    chrome = _object(data.get("color_chrome", {}), ("effect", "fx_blue"), f"{ident}: color_chrome")
    cce = _int(chrome.get("effect", 0), 0, 2, f"{ident}: color_chrome effect")
    blue = chrome.get("fx_blue", 0)
    if blue != FX_BLUE_IN_MATRIX:
        _int(blue, 0, 2, f"{ident}: color_chrome fx_blue")

    toned = _object(data.get("toning", {}), PARTS, f"{ident}: toning")
    toning = []
    for part in PARTS:
        for v in _list(toned.get(part, [0, 0, 0]), 3, f"{ident}: toning {part}"):
            toning.append(_int(v, -TONING_MAX, TONING_MAX, f"{ident}: toning {part}"))

    maps = data.get("maps")
    if maps is not None:
        _object(maps, tuple(MAP_CHANNELS), f"{ident}: maps")
        for c in MAP_CHANNELS:
            m = _list(maps.get(c), MAP_N, f"{ident}: map {c}")
            for v in m:
                _int(v, 0, 1023, f"{ident}: map {c}")
            _need(all(b >= a for a, b in zip(m, m[1:])), f"{ident}: map {c} falls somewhere")
        _need(not curve and cce == 0 and not any(toning),
              f"{ident}: a look with maps has no curve, color chrome effect or toning")

    return Look(ident, _text(data["label"], 14, f"{ident}: label"), _text(data["tag"], 4, f"{ident}: tag"),
                _text(data["menu"], 7, f"{ident}: menu"), tuple(v for r in rows for v in r), picture, curve, tuple(shift), level, size,
                _int(data.get("halation", 0), 0, 3, f"{ident}: halation"), cce, blue, tuple(toning), maps, tuple(warmth))


def dumps(data: dict) -> str:
    """A look file's text: a line a key, the matrix a line a row."""
    lines = []
    for key, value in data.items():
        if key == "matrix":
            rows = ",\n".join(f"    {json.dumps(row)}" for row in value)
            lines.append(f'  "matrix": [\n{rows}\n  ]')
        else:
            lines.append(f"  {json.dumps(key)}: {json.dumps(value)}")
    return "{\n" + ",\n".join(lines) + "\n}\n"


def read_file(path: Path):
    def unique(pairs):
        keys = [k for k, _ in pairs]
        _need(len(keys) == len(set(keys)), f"{path.name}: a key twice in {keys}")
        return dict(pairs)

    try:
        return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique)
    except (OSError, ValueError) as e:
        raise LookError(f"{path.name}: {e}") from e


def load(looks_dir: Path = LOOKS_DIR) -> list[Look]:
    """The looks in looks/index.json's order, which is their number in the camera."""
    ids = read_file(looks_dir / INDEX)
    _need(isinstance(ids, list) and all(isinstance(i, str) for i in ids), f"{INDEX}: not a list of ids")
    _need(len(ids) == len(set(ids)), f"{INDEX}: an id twice")
    unlisted = sorted({p.stem for p in looks_dir.glob("*.json")} - set(ids) - {Path(INDEX).stem})
    _need(not unlisted, f"{INDEX} does not list {', '.join(unlisted)}")
    return [parse(i, read_file(looks_dir / f"{i}.json")) for i in ids]
