"""The GF1 picture in docs/images/, made in the simulator instead of photographed: the FILM MODE button's screen over live view.

    uv run python tests/gf1/gf1_screens.py

Needs the two stock images, the mn10300-elf toolchain and its simulator (on Windows: in WSL). The camera's own code draws the menu, with
the code of lumixfw/card/ in the image. The rest is made up: the menu's colours are matched by eye to a photo of the camera, and live
view is the drawn scene of the E-P2's pictures, with each look worked out from its file and simple tone curves. Nothing in the picture is
computed from the cameras' curves, which must not be in the repository."""

import sys
import tempfile
import tomllib
from dataclasses import replace
from pathlib import Path

import numpy as np

if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import test_gf1_card as screen
from conftest import ROOT
from ep2_screens import IMAGES, scene
from PIL import Image

from looklab import looks
from looklab.camera import CONTRAST, CURVE_N, GAMMA, Camera
from lumixfw import cardlooks as card

NAME = "gf1-film-mode-screen.png"
WIDTH, SCALE, GAP = 360, 2, 24  # the screen is 3:2, live view 4:3 in the middle of it
SHOWN = ("nature", 0), ("vibrant", 0), ("dynamic-bw", 0), ("nature", 1)  # film mode, row of the menu
ENGLISH, P, MIDDLE = 1, 0x0B, bytes([2] * 4)

BLACK, WHITE, YELLOW, BAR, CHOSEN = (16, 16, 12), (245, 245, 245), (250, 215, 40), (240, 200, 45), (170, 175, 205)
# Colour number: colour and how much of live view it hides. 31 to 52 are the shades of the bar.
COLOURS = {0: (BLACK, 0), 1: (BLACK, 1), 2: (WHITE, 1), 6: (YELLOW, 1), 23: (YELLOW, 1), 0x81: ((24, 25, 22), .62),
           85: ((235, 60, 50), 1), 105: ((60, 150, 235), 1), 7: ((70, 190, 80), 1)}


def made_up() -> Camera:
    """The model of looklab/camera.py with an ordinary gamma, and an S curve for contrast, in place of the camera's tables."""
    x = np.linspace(0, 1, 256)
    curves = [x] * CURVE_N
    curves[GAMMA] = x ** (1 / 2.2)
    for step, n in CONTRAST.items():
        curves[n] = x + .3 * step * x * (1 - x) * (2 * x - 1)
    return Camera(curves)


def paint(raw: bytes, view: np.ndarray, chosen: bool) -> Image.Image:
    """The menu's two layers over live view."""
    colours = COLOURS | {n: (BAR if chosen else CHOSEN, 1) for n in range(31, 53)}
    size = screen.LINE * screen.LINES
    menu, title = (np.frombuffer(raw[i * size:][:size], np.uint8).reshape(screen.LINES, screen.LINE)[:, :WIDTH] for i in (0, 1))
    assert title.any() and not (menu.astype(bool) & title.astype(bool)).any()
    both = (menu | title).repeat(SCALE, 0).repeat(SCALE, 1)
    assert set(np.unique(both)) <= set(colours)
    ink, hides = np.zeros((256, 3)), np.zeros(256)
    for n, (colour, share) in colours.items():
        ink[n], hides[n] = colour, share
    out = np.full((*both.shape, 3), 8.0)
    side = (out.shape[1] - view.shape[1]) // 2
    out[:, side:side + view.shape[1]] = view * 255
    share = hides[both][..., None]
    return Image.fromarray((out * (1 - share) + ink[both] * share).round().astype(np.uint8))


def picture(folder: Path) -> Image.Image:
    """The screen with the first looks of looks/gf1.toml."""
    known = {x.id: x for x in looks.load()}
    slots = tomllib.loads((ROOT / "looks" / "gf1.toml").read_text(encoding="utf-8"))["slots"]
    slots = {mode: look for mode, look in slots.items() if look}
    # the screen shows only the names, so the tables of made looks will do
    names = [replace(screen.made(x, bw=mode.endswith("-bw")), label=known[x].label) for mode, x in slots.items()]
    data = screen.image(card.edits(names, slots, load=False))
    cases = [(0x1005, card.MODES.index(mode), row, P, ENGLISH) for mode, row in SHOWN]
    camera, photo = made_up(), np.asarray(scene()) / 255
    drawn = screen.drawn(folder, data, cases, MIDDLE, (screen.PIXELS, screen.TITLE))
    parts = [paint(raw, camera.look(photo, known[slots[mode]]), row == 0) for raw, (mode, row) in zip(drawn, SHOWN)]
    w, h = parts[0].size
    out = Image.new("RGB", (2 * w + GAP, 2 * h + GAP), "white")
    for i, part in enumerate(parts):
        out.paste(part, (i % 2 * (w + GAP), i // 2 * (h + GAP)))
    return out


def main() -> None:
    with tempfile.TemporaryDirectory() as folder:
        picture(Path(folder)).save(IMAGES / NAME, optimize=True)
    print(IMAGES / NAME)


if __name__ == "__main__":
    main()
