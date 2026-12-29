"""The E-P2 pictures in docs/images/, made in the simulator instead of photographed.

    uv run python tests/ep2_screens.py                      # the menu pictures
    uv run python tests/ep2_screens.py --live SCRN04P0.BIN  # and the two over live view

Needs what test_pages.py needs: the stock image, the mn10300-elf toolchain and its simulator (on Windows: in WSL). The menus are drawn
by the camera's own code with the plugin's rows in them (sim/screens/); test_screens.py compares one with a screen read from the camera.
--live is a shooting screen as plugin/screenprobe reads it from the camera (part 0, the 16-colour layer; not in the repository). The
plugin's text is put on it by osdtext.c built for this computer (needs gcc), over a drawn scene."""

import argparse
import ctypes
import math
import re
import shutil
import struct
import subprocess
import tempfile
import tomllib
from pathlib import Path

import numpy as np
from conftest import ROOT, SIM, TOOLCHAIN, stock_image
from PIL import Image, ImageDraw
from test_pages import BASE, CAMERA, END, FILMLOOK, built

from looklab import looks
from olyfw import container, plugin

IMAGES = ROOT / "docs" / "images"
WIDTH, HEIGHT, SCALE = 320, 240, 2
STEPS = {3: "ep2-menu-rows.png", 4: "ep2-look-list.png"}  # after how many keys of screens.c
MAGIC, REQUEST, HEAD = 0x544F4853, 0x78, 16 + 64 + 256 + 1024
LAYER_16, LAYER_256 = (0xAF010000, 0xAF064600), (0xAEEBE800, 0xAEF67400)
FILL, COPY, MOVE, PALETTE, CLEAR = 0, 1, 2, 3, 0xFF
RAM = (("0xafc00000,0x400000"), ("0x99200000,0x1000"), ("0xaec00000,0x200000"), ("0xaee00000,0x380000"))
ALIASES = ("0x6f180000,0x600000,0xaf180000", "0x60200000,0x300000,0xa0200000")


def stock() -> list[bytearray]:
    return [bytearray(b.body) for b in container.unpack(stock_image()).blocks]


def parts(blocks: list[bytearray], language: str) -> dict[str, tuple[int, bytes]]:
    """What the camera has in RAM: its code and tables, the pictures and one language's texts, each with its address."""
    main, more = blocks[0], blocks[1]
    cut = {"main": (BASE, main[: END - BASE]), "draw": (0x6F533000, main[0x6F533000 - BASE : 0x6F6043C0 - BASE]),
           "common": (0xAFC84B00, more[0x7E0:0x1EDED4])}
    if language == "ja":
        return cut | {"ja": (0xAFE8FE40, more[0x1EDFE0:0x29B6C4])}
    # the plugin names its looks in both languages' tables: the Japanese one is where test_pages.py has it
    return cut | {"en": (0xAFE8FE40, more[0x29B7E0:0x2CD76C]), "ja": (0xAFCA1E60 + 0x290000, more[0x290000:0x2A0000])}


def run(folder: Path, blocks: list[bytearray], language: str, define: str = "") -> "list[Screen]":
    source = folder / "screens"
    source.mkdir()
    for path in FILMLOOK.glob("*.[ch]"):
        if path.name not in ("grain.c", "preview.c", "osdname.c", "osdtext.c", "panel.c", "main.c"):
            shutil.copy(path, source)
    shutil.copy(FILMLOOK / "main.c", source / "main.inc")
    pages = (SIM / "pages" / "harness.c").read_text(encoding="utf-8").replace('#include "main.c"', '#include "main.inc"')
    pages = pages[: pages.index("static uint16_t image_popup")]
    (source / "harness.c").write_text(f"#define LOOKS {len(looks.load()) - 1}\n{define}\n{pages}"
                                      + (SIM / "screens" / "screens.c").read_text(encoding="utf-8"), encoding="utf-8")
    hooks = tomllib.loads((FILMLOOK / "plugin.toml").read_text(encoding="utf-8"))["hooks"]
    hooks = [h for h in hooks if h not in ("queue_send", "img_exec", "img_block_convert")]
    (source / "plugin.toml").write_text(f"hooks = {hooks}\n".replace("'", '"'))
    memory = parts(blocks, language)
    entry = (SIM / "pages" / "entry.S").read_text()
    entry = entry[entry.index("\t.text") :] + (SIM / "screens" / "entry.S").read_text()
    for name, (_, data) in memory.items():
        (folder / f"{name}.bin").write_bytes(data)
        entry = f'\t.section .fw.{name},"awx"\n\t.incbin "{folder / name}.bin"\n' + entry
    (source / "entry.S").write_text(entry)
    camera = CAMERA | {"gui_start": 0x6F3C6A1E, "screen": 0x6F3C6B2B}
    elf = plugin.link(source, folder / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place", "-Wl,--wrap=oly_hook_install",
        *(f"-Wl,--section-start=.fw.{n}=0x{a:x}" for n, (a, _) in memory.items()),
        *(f"-Wl,--defsym=camera_{n}=0x{a:x}" for n, a in camera.items())))
    done = subprocess.run([TOOLCHAIN.tool("run"), *(x for a in ALIASES for x in ("--memory-alias", a)),
                           *(x for r in RAM for x in ("--memory-region", r)), str(elf)], check=False, capture_output=True, timeout=60)
    if done.returncode:
        raise RuntimeError(f"check {done.returncode} (sim/screens/screens.c)\n{done.stderr.decode(errors='replace')}")
    return list(screens(done.stdout, list(memory.values())))


class Screen:
    """The two layers a menu is on, as the camera has them: the menu's 16 colours over a 256-colour background."""

    def __init__(self, step: int, palette: np.ndarray, back_palette: np.ndarray):
        self.step, self.palette, self.back_palette = step, palette, back_palette
        self.pixels, self.back = (np.zeros((HEIGHT, WIDTH), np.uint8) for _ in range(2))

    def image(self) -> Image.Image:
        over, under = self.palette[self.pixels], self.back_palette[self.back]
        return Image.fromarray(np.where(over[..., 3:] == 0, under, over)[..., :3]).resize((WIDTH * SCALE, HEIGHT * SCALE), Image.NEAREST)


def screens(out: bytes, memory: list[tuple[int, bytes]]):
    """Does the drawing requests that screens.c wrote out."""

    def at(address: int, size: int) -> bytes:
        for start, data in memory:
            if start <= address and address + size <= start + len(data):
                return data[address - start : address - start + size]
        raise ValueError(f"nothing at {address:#x}")

    place = 0
    while place < len(out):
        magic, step, count, _ = struct.unpack_from("<4I", out, place)
        assert magic == MAGIC
        head = np.frombuffer(out[place + 16 : place + HEAD], np.uint8)
        screen, codes = Screen(step, head[:64].reshape(16, 4), head[320:].reshape(256, 4)), head[64:320]
        place += HEAD
        for _ in range(count):
            op, target, x, y, source, w, h, flags = struct.unpack_from("<H2xI6x2hxx I10x2H2xI", out, place)
            colours = np.frombuffer(out, np.uint16, 4, place + 0x2C)
            place += REQUEST
            if op == PALETTE or target in (0, *(LAYER_16 if op == MOVE else ())):
                continue  # a palette, a layer cleared as a whole, or one buffer copied to the other
            if target in LAYER_256:
                if op == COPY:
                    assert (x, y, w, h) == (0, 0, WIDTH, HEIGHT)
                    screen.back = codes[np.frombuffer(at(source + 4, w * h), np.uint8).reshape(h, w)]
            elif target in LAYER_16 and op == FILL:
                screen.pixels[y : y + h, x : x + w] = source & 15
            elif target in LAYER_16 and op == COPY:
                assert flags == 4 and x >= 0 and y >= 0
                area = screen.pixels[y:, x:]
                picture = colours[unpack(at, source)][: area.shape[0], : area.shape[1]]
                area = area[: picture.shape[0], : picture.shape[1]]
                area[picture != CLEAR] = picture[picture != CLEAR]
        yield screen


def unpack(at, address: int) -> np.ndarray:
    """A picture of the firmware with 4 colours: 12 bits height - 1, 12 bits width - 1, a byte for the format, then for each run of
    pixels in a row 4 bits, low half of a byte first: the colour above the length - 1."""
    size = int.from_bytes(at(address, 3), "little")
    height, width = (size & 0xFFF) + 1, (size >> 12) + 1
    assert at(address + 3, 1) == b"\1"
    place, pixels = 0, bytearray()
    for _ in range(height):
        x = 0
        while x < width:
            run = at(address + 4 + place // 2, 1)[0] >> 4 * (place & 1) & 15
            pixels += bytes([run >> 2]) * ((run & 3) + 1)
            x += (run & 3) + 1
            place += 1
        assert x == width
    return np.frombuffer(pixels, np.uint8).reshape(height, width)


def layer(data: bytes) -> np.ndarray:
    """A 16-colour layer from the camera: two pixels a byte, the left one in the low half."""
    pairs = np.frombuffer(data, np.uint8)
    return np.stack([pairs & 15, pairs >> 4], 1).reshape(HEIGHT, WIDTH)


def scene() -> Image.Image:
    """Something to photograph: sky, hills, a barn, a tree and a person."""
    k, w, h = 4, 640, 480  # drawn larger, for smooth edges

    def fade(top: tuple[int, ...], bottom: tuple[int, ...], y0: int, y1: int) -> Image.Image:
        t = np.clip((np.arange(h * k) / k - y0) / (y1 - y0), 0, 1)[:, None, None]
        return Image.fromarray(np.broadcast_to(np.array(top) * (1 - t) + np.array(bottom) * t, (h * k, w * k, 3)).round().astype(np.uint8))

    im = fade((77, 134, 194), (217, 228, 230), 0, 290)
    draw = ImageDraw.Draw(im)

    def disc(x: float, y: float, r: float, colour: str, ry: float | None = None) -> None:
        draw.ellipse([(x - r) * k, (y - (ry or r)) * k, (x + r) * k, (y + (ry or r)) * k], fill=colour)

    def shape(points: list[tuple[float, float]], colour: str) -> None:
        draw.polygon([(x * k, y * k) for x, y in points], fill=colour)

    def hill(y: float, height: float, step: float, start: float) -> list[tuple[float, float]]:
        top = [(x, y - height * math.sin(x * step + start) - height * .4 * math.sin(x * step * 2.3 + start)) for x in range(0, w + 4, 4)]
        return [(0, h), *top, (w, h)]

    for x, y, r in ((190, 92, 22), (220, 78, 32), (258, 92, 24), (470, 120, 17), (495, 110, 24), (524, 121, 17)):
        disc(x, y, r, "#f6f3ea")
    shape(hill(236, 34, .011, .6), "#8fa3b4")
    shape(hill(284, 22, .013, 2.2), "#5d7d62")
    mask = Image.new("1", im.size)
    ImageDraw.Draw(mask).polygon([(x * k, y * k) for x, y in hill(328, 9, .009, 4)], fill=1)
    im.paste(fade((169, 164, 82), (91, 122, 53), 300, 470), mask=mask)
    shape([(400, 236), (520, 236), (520, 330), (400, 330)], "#a5342b")
    shape([(520, 236), (566, 236), (566, 330), (520, 330)], "#7d251f")
    shape([(388, 238), (422, 192), (544, 192), (576, 238)], "#4a4d52")
    shape([(440, 274), (476, 274), (476, 330), (440, 330)], "#e9e2d2")
    shape([(446, 281), (470, 281), (470, 330), (446, 330)], "#2b2320")
    shape([(104, 300), (116, 300), (116, 352), (104, 352)], "#4a3626")
    for x, y, r in ((110, 262, 44), (145, 280, 35), (80, 286, 33)):
        disc(x, y, r, "#34552c")
        disc(x - 9, y - 10, r * .6, "#577a38")
    disc(282, 480, 70, "#e0b33a", 128)
    shape([(268, 318), (296, 318), (296, 364), (268, 364)], "#c28e70")
    disc(282, 290, 34, "#3a261c", 40)
    shape([(248, 290), (316, 290), (316, 326), (248, 326)], "#3a261c")
    disc(282, 298, 27, "#d9a585", 34)
    return im.resize((w, h), Image.LANCZOS)


def with_text(folder: Path, base: np.ndarray, lines: list[tuple[str, int | None, int]]) -> np.ndarray:
    """The layer with osdtext.c's text on it: each line with its x (None: in the middle) and y."""
    library = folder / "osdtext.so"
    if not library.exists():
        subprocess.run([shutil.which("gcc") or "gcc", "-shared", "-fPIC", "-O2", "-o", str(library), str(FILMLOOK / "osdtext.c")], check=True)
    header = (FILMLOOK / "osdtext.h").read_text(encoding="utf-8")
    most, scale = (int(re.search(rf"#define {n} (\d+)", header)[1]) for n in ("OSDTEXT_MAX", "OSDTEXT_SCALE"))
    wide, high = most * 6 * scale + 2, 7 * scale + 2

    class Text(ctypes.Structure):
        _fields_ = [("w", ctypes.c_uint16), ("pix", (ctypes.c_uint8 * wide) * high)]

    out = base.copy()
    for text, x, y in lines:
        drawn = Text()
        ctypes.CDLL(str(library)).osdtext_render(ctypes.byref(drawn), text.encode())
        ink = np.array(drawn.pix, np.uint8)[:, : drawn.w]
        left = (WIDTH - drawn.w) // 2 if x is None else x
        area = out[y : y + high, left : left + drawn.w]
        area[ink != 0] = ink[ink != 0]
    return out


def live(folder: Path, base: np.ndarray, palette: np.ndarray) -> dict[str, Image.Image]:
    """The shooting screen with the look's name, and with the look panel, for the choices of the menu pictures."""
    source = (FILMLOOK / "osdname.c").read_text(encoding="utf-8")
    at = {n: int(re.search(rf"#define OSD_{n} (\d+)u", source)[1]) for n in ("TAG_X", "TAG_Y", "Y", "LINE_STEP")}
    look = looks.load()[1]
    lines = {"ep2-look-tag.png": [(look.menu, at["TAG_X"], at["TAG_Y"])],
             "ep2-look-panel.png": [(f"<{look.label}>", None, at["Y"] - at["LINE_STEP"]), (" GRAIN LOW ", None, at["Y"])]}
    out = {}
    for name, texts in lines.items():
        over = Image.fromarray(palette[with_text(folder, base, texts)]).resize((WIDTH * SCALE, HEIGHT * SCALE), Image.NEAREST)
        over = np.array(over)
        out[name] = Image.fromarray(np.where(over[..., 3:] == 0, np.array(scene()), over[..., :3]))
    return out


def menus(folder: Path) -> tuple[dict[str, Image.Image], np.ndarray]:
    """The menu pictures, and the colours of the 16-colour layer."""
    drawn = run(folder, built(), "en")
    return {STEPS[s.step]: s.image() for s in drawn if s.step in STEPS}, drawn[0].palette


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--live", type=Path, help="a shooting screen read from the camera (plugin/screenprobe, part 0)")
    parser.add_argument("--out", type=Path, default=IMAGES)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        pictures, palette = menus(Path(folder))
        if args.live:
            pictures |= live(Path(folder), layer(args.live.read_bytes()), palette)
    for name, picture in pictures.items():
        picture.save(args.out / name, optimize=True)
        print(args.out / name)


if __name__ == "__main__":
    main()
