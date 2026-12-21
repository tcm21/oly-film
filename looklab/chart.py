"""A chart of colours to take through another program's edits, and back as a cube.

The chart is an image of patches: every point of an 18-point cube (each value an exact 8-bit one),
and six reference colours repeated at nine places. Lightroom (or any editor) develops it like a
camera JPEG; the export is read back as the cube from stock JPEG to edited. Only an edit that
treats a colour the same everywhere in the picture is a cube: the repeats show when one does not.
Needs numpy and Pillow.
"""

import io
from pathlib import Path

import numpy as np
from PIL import Image, ImageCms

from .cube import Cube

NAME = "E-P2 chart.jpg"
SIZE = 18                        # cube points a side; SIZE - 1 divides 255
CELL, COLS, ROWS = 32, 96, 64    # patch pixels (chroma blocks stay inside), patches across and down
WIDTH, HEIGHT = COLS * CELL, ROWS * CELL
REFERENCES = ((128, 128, 128), (60, 60, 60), (200, 150, 120), (200, 40, 40), (40, 160, 60), (40, 60, 180))
_MOST_APART = 2.5                # levels: how far a reference's copies may differ
_GRAINY = 3.0                    # levels: standard deviation inside a flat patch


class ChartError(Exception):
    pass


def _layout() -> tuple[list, list]:
    """(slot of each cube point in r-slowest snake order, [slots of each reference's copies])."""
    refs = [[] for _ in REFERENCES]
    taken = set()
    for top in (0, ROWS // 2 - 1, ROWS - 2):           # three by two patches at nine places
        for left in (0, COLS // 2 - 1, COLS - 3):
            for k in range(len(REFERENCES)):
                slot = (top + k // 3, left + k % 3)
                refs[k].append(slot)
                taken.add(slot)
    # across and back, so that neighbouring patches hold like colours
    free = [(y, x if y % 2 == 0 else COLS - 1 - x) for y in range(ROWS) for x in range(COLS)]
    return [s for s in free if s not in taken][:SIZE**3], refs


def _points():
    """The cube's indices in an order where each differs from the last by one step."""
    for r in range(SIZE):
        gs = range(SIZE) if r % 2 == 0 else range(SIZE - 1, -1, -1)
        for i, g in enumerate(gs):
            forward = (r * SIZE + i) % 2 == 0
            for b in (range(SIZE) if forward else range(SIZE - 1, -1, -1)):
                yield r, g, b


def image() -> np.ndarray:
    a = np.full((HEIGHT, WIDTH, 3), 128, np.uint8)

    def put(slot, rgb):
        y, x = slot[0] * CELL, slot[1] * CELL
        a[y:y + CELL, x:x + CELL] = rgb

    slots, refs = _layout()
    for slot, point in zip(slots, _points(), strict=True):
        put(slot, np.array(point) * (255 // (SIZE - 1)))
    for colour, places in zip(REFERENCES, refs):
        for slot in places:
            put(slot, colour)
    return a


def write(path: Path) -> None:
    """A JPEG without a colour profile, as the camera's are."""
    Image.fromarray(image()).save(path, "JPEG", quality=100, subsampling=0)


def read(path: Path) -> tuple[Cube, list[str]]:
    """(the cube from the chart to the exported picture, warnings)."""
    with Image.open(path) as im:
        if im.size != (WIDTH, HEIGHT):
            raise ChartError(f"{path.name} is {im.size[0]} x {im.size[1]}, the chart {WIDTH} x {HEIGHT}: "
                             "export it full size, without cropping or turning it")
        icc = im.info.get("icc_profile")
        if icc:
            name = ImageCms.getProfileDescription(ImageCms.ImageCmsProfile(io.BytesIO(icc))).strip()
            if "srgb" not in name.lower():
                raise ChartError(f"{path.name} is in {name}: export it as sRGB")
        a = np.asarray(im.convert("RGB"), np.float32)

    def inner(slot) -> np.ndarray:
        y, x = slot[0] * CELL + CELL // 4, slot[1] * CELL + CELL // 4
        return a[y:y + CELL // 2, x:x + CELL // 2].reshape(-1, 3)

    slots, refs = _layout()
    apart = max(float(np.ptp([inner(s).mean(0) for s in places], axis=0).max()) for places in refs)
    if apart > _MOST_APART:
        raise ChartError(f"the same colour came out up to {apart:.0f} levels apart in different places: the "
                         "edit depends on where a pixel is (vignette, mask, Dehaze, Clarity, Highlights, "
                         "Shadows ...), and a look cannot. Undo those and export again.")
    table = np.zeros((SIZE,) * 3 + (3,))
    spread = []
    for slot, point in zip(slots, _points(), strict=True):
        patch = inner(slot)
        table[point] = patch.mean(0) / 255
        spread.append(patch.std(0).max())
    luma = table @ (0.2126, 0.7152, 0.0722)
    if any(np.diff(luma, axis=axis).mean() <= 0 for axis in range(3)):
        raise ChartError(f"{path.name} does not read as the chart: was it flipped, or is it another picture?")
    warnings = []
    if np.median(spread) > _GRAINY:
        warnings.append("the patches are grainy: grain and noise are not part of a look")
    return Cube(table), warnings
