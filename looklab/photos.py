"""Compare the model with camera JPEGs.

The photos are E-P2 files as they come off the card: stock JPEGs (FILM LOOK OFF) and, for each, the
same RAW developed again in RAW Data Edit with looks on, or with FILM LOOK OFF and another
contrast or saturation. Nothing has to be named or listed: files
of one shot share their capture time, and the camera records the colour matrix it used in the
Olympus maker note, which says which look each JPEG has.
"""

import struct
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image

from .camera import Camera, compose, oklab
from .looks import Look

BLOCK = 16  # pixels: errors are of block means, so noise and sharpening count little
_TYPE_SIZE = {1: 1, 2: 1, 3: 2, 4: 4, 5: 8, 7: 1, 8: 2, 9: 4, 10: 8, 13: 4}


class PhotoError(Exception):
    pass


@dataclass(frozen=True)
class Shot:
    path: Path
    time: str
    matrix: tuple[int, ...]  # Q7, as composed by the camera
    contrast: int
    saturation: int = 0


def _ifd(note: bytes, at: int) -> dict:
    out = {}
    for i in range(struct.unpack_from("<H", note, at)[0]):
        tag, kind, n, value = struct.unpack_from("<HHII", note, at + 2 + 12 * i)
        size = _TYPE_SIZE.get(kind, 1) * n
        out[tag] = (kind, n, at + 2 + 12 * i + 8 if size <= 4 else value, value)
    return out


def maker_note(note: bytes) -> tuple[tuple[int, ...], int, int]:
    """(the Q7 colour matrix, the contrast setting, the saturation setting) of an Olympus maker note."""
    if not note.startswith(b"OLYMPUS\0II"):
        raise PhotoError("no Olympus maker note")
    top = _ifd(note, 12)

    def sub(tag: int) -> dict:
        kind, n, at, value = top[tag]
        return _ifd(note, value if kind in (4, 13) and n == 1 else at)

    settings, processing = sub(0x2020), sub(0x2040)
    q8 = struct.unpack_from("<9h", note, processing[0x0200][2])  # ColorMatrix, 256 = 1.0
    contrast, saturation = (struct.unpack_from("<h", note, settings[tag][2])[0] for tag in (0x0505, 0x0503))
    return tuple(v // 2 for v in q8), contrast, saturation


def read(path: Path) -> Shot:
    with Image.open(path) as im:
        exif = im.getexif().get_ifd(0x8769)
    try:
        matrix, contrast, saturation = maker_note(exif[0x927C])
        return Shot(path, exif[36867], matrix, contrast, saturation)
    except (KeyError, struct.error, PhotoError) as e:
        raise PhotoError(f"{path.name}: not an E-P2 JPEG as the camera wrote it ({e})") from e


def group(shots: list[Shot], looks: list[Look]) -> list[tuple[Shot, list[tuple[Look, Shot]]]]:
    """[(stock shot, [(look, shot)])] per capture time. The stock shot is the one whose matrix
    gives every other one's by composing a look with it, the one with the most neutral settings
    if several do. A second stock JPEG with other settings counts as the look Off."""
    by_time: dict[str, list[Shot]] = {}
    for s in shots:
        by_time.setdefault(s.time, []).append(s)
    out = []
    for time, same in sorted(by_time.items()):
        for base in sorted(same, key=lambda s: abs(s.contrast) + abs(s.saturation)):
            found = []
            for s in same:
                if s is base:
                    continue
                other = (s.contrast, s.saturation) != (base.contrast, base.saturation)
                hits = [x for x in looks if (x.id != "Off" or other)
                        and tuple(compose(x.matrix, base.matrix)) == s.matrix]
                if len(hits) != 1:
                    break
                found.append((hits[0], s))
            else:
                if found:
                    out.append((base, found))
                    break
        else:
            names = ", ".join(s.path.name for s in same)
            raise PhotoError(f"shot of {time} ({names}): needs one stock JPEG and its looks")
    return out


def blocks(path: Path) -> tuple[np.ndarray, np.ndarray]:
    """(mean RGB 0..1, largest channel's standard deviation in levels) of each block."""
    with Image.open(path) as im:
        a = np.asarray(im.convert("RGB"), np.float32)
    h, w = a.shape[0] // BLOCK, a.shape[1] // BLOCK
    a = a[:h * BLOCK, :w * BLOCK].reshape(h, BLOCK, w, BLOCK, 3)
    return (a.mean((1, 3)) / 255).reshape(-1, 3).astype(float), a.std((1, 3)).max(-1).reshape(-1)


def compare(camera: Camera, folder: Path, looks: list[Look], predict=None) -> dict[str, dict]:
    """Per look: Oklab error (x100) of the model, and how far the look is from stock at all.
    `predict(rgb, look, stock_shot, shot)` replaces the model's answer."""
    if predict is None:
        def predict(rgb, look, stock, shot):
            return camera.look(rgb, look, stock.matrix, stock.contrast, stock.saturation,
                               (shot.contrast, shot.saturation))
    shots = [read(p) for p in sorted(folder.glob("*.[Jj][Pp][Gg]"))]
    if not shots:
        raise PhotoError(f"{folder}: no JPEG files")
    got: dict[str, list] = {}
    for stock, others in group(shots, looks):
        a, spread = blocks(stock.path)
        for look, shot in others:
            b, _ = blocks(shot.path)
            # clipped blocks cannot be run backwards; busy ones carry sharpening halos
            ok = ((a.max(1) < 250 / 255) & (a.min(1) > 3 / 255) & (b.max(1) < 250 / 255)
                  & (b.min(1) > 3 / 255) & (spread < 8))
            model = predict(a[ok], look, stock, shot)
            pair = [np.linalg.norm(oklab(x) - oklab(b[ok]), axis=-1) * 100 for x in (model, a[ok])]
            name = look.id
            if name == "Off":
                name = f"Off c{shot.contrast:+d} s{shot.saturation:+d}"
            got.setdefault(name, []).append(pair)
    out = {}
    for ident, pairs in got.items():
        model, stock = (np.concatenate([p[i] for p in pairs]) for i in (0, 1))
        out[ident] = {"shots": len(pairs), "blocks": len(model), "mean": float(model.mean()),
                      "p90": float(np.percentile(model, 90)), "untouched": float(stock.mean())}
    return out
