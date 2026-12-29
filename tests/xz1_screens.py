"""The XZ-1 pictures in docs/images/, made in the simulator instead of photographed.

    uv run python tests/xz1_screens.py

Needs the XZ-1's stock image, the mn10300-elf toolchain and its simulator (on Windows: in WSL). The camera's own GUI code makes and
paints the menu, with the plugin's rows in it (sim/xzscreens/); this does the drawing requests. Of this camera there is no screen read
from its memory to compare with, as there is for the E-P2. The same three screens in Japanese (--japanese) were compared with photos
of the camera: the same texts and states, the rows in place to within a few pixels, which is how exact the photos are. They are over-exposed, so they do not
confirm how bright the greys are."""

import argparse
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from conftest import ROOT, SIM, TOOLCHAIN
from PIL import Image
from test_xz1_image import COPY_END, STOCK

from olyfw import cameras, container, plugin

IMAGES = ROOT / "docs" / "images"
WIDTH, HEIGHT = 640, 480
ENGLISH, JAPANESE = 1, 0
VIVID, NATURAL = 0x2A, 0x2B
TEAL_ORANGE, KODACHROME, NORMAL = 19, 5, 1
SHOTS = {
    "xz1-menu-rows.png": {"PAGE": VIVID, "ROW": 5, "LOOK": TEAL_ORANGE, "GRAIN": 3, "LIST": -1},
    "xz1-film-look-list.png": {"PAGE": VIVID, "ROW": 4, "LOOK": TEAL_ORANGE, "GRAIN": 3, "LIST": KODACHROME},
    "xz1-grain-grey.png": {"PAGE": NATURAL, "ROW": 4, "LOOK": 0, "GRAIN": 1, "LIST": -1},
}
DATA = (0x6F02AE00, 0x6F038C9C, 0x60621500)  # variables with a start value: where they are in block 0, and where the start copies them
MORE, REQUEST = 0x90000000, 0x80
FRAME = 0xC0600000  # the 256-colour layer's buffer that is drawn in
REGIONS = ("0x60000000,0x1000000,0xa0000000", "0x6ec00000,0xb10000", "0x90000000,0x2300000", "0x9b000000,0x4000000", "0xaf600000,0xa00000")
FILL, PICTURE, COPY = 0, 1, 3


class Calls:
    """The CALL instructions in the camera's code: each names the registers and the frame of the function it goes to."""

    def __init__(self, code: bytes, base: int):
        data = np.frombuffer(code, np.uint8)
        found = []
        for op, size in ((0xDD, 4), (0xCD, 2)):
            at = np.flatnonzero(data[:-7] == op)
            far = sum(data[at + 1 + i].astype(np.int64) << 8 * i for i in range(size))
            far = np.where(far >= 1 << (8 * size - 1), far - (1 << 8 * size), far)
            found.append(np.stack([at + base + far, data[at + 1 + size].astype(np.int64), data[at + 2 + size].astype(np.int64)], 1))
        self.all = np.concatenate(found)

    def shape(self, address: int) -> tuple[int, int]:
        kinds, count = np.unique(self.all[self.all[:, 0] == address][:, 1:], axis=0, return_counts=True)
        assert len(kinds), f"nothing calls {address:#x}"
        registers, frame = kinds[count.argmax()].tolist()
        return registers, frame

    def between(self, start: int, end: int) -> list[int]:
        targets, count = np.unique(self.all[:, 0], return_counts=True)
        return [int(t) for t, n in zip(targets, count, strict=True) if start <= t < end and n > 2]


def build(folder: Path, shots: dict[str, dict[str, int]], language: int) -> dict[str, Path]:
    """One program for each picture: the camera's memory, menu.c and the harness."""
    base = cameras.load("xz1").base
    blocks = [b.body for b in container.unpack(STOCK.read_bytes()).blocks[:2]]
    memory = {"main": (base, blocks[0][: COPY_END - base]), "data": (DATA[2], blocks[0][DATA[0] - base : DATA[1] - base]),
              "more": (MORE, blocks[1])}
    calls = Calls(memory["main"][1], base)
    harness = (SIM / "xzscreens" / "screens.c").read_text(encoding="utf-8")
    entry = (SIM / "xzscreens" / "entry.S").read_text(encoding="utf-8")
    for name, (_, data) in memory.items():
        (folder / f"{name}.bin").write_bytes(data)
        entry += f'\t.section .fw.{name},"awx"\n\t.incbin "{folder / name}.bin"\n'
    called = sorted(set(re.findall(r"\bCALL_([0-9a-f]{8})", harness)))
    entry += "\t.text\n\t.global _camera_calls, _camera_calls_end\n_camera_calls:\n"
    head = []
    for name in called:
        registers, frame = calls.shape(int(name, 16))
        names = ",".join(r for bit, r in ((0x80, "d2"), (0x40, "d3"), (0x20, "a2"), (0x10, "a3")) if registers & bit)
        assert not registers & 15
        entry += f"\t.global _call_{name}\n_call_{name}:\tcall camera_{name},[{names}],{frame}\n\tjmp _camera_back\n"
        head.append(f"extern uint8_t call_{name}[];\n#define CALL_{name} ((uint32_t)call_{name})\n")
    entry += "_camera_calls_end:\n"
    for name in sorted(set(re.findall(r"\bREPLACE_([0-9a-f]{8})", harness))):
        head.append("#define REPLACE_{0} 0x{0}u, {1:#x}u, {2:#x}u\n".format(name, *calls.shape(int(name, 16))))
    system = [(a, *calls.shape(a)) for a in calls.between(0x6EC90000, 0x6EC91000)]
    head.append("#define SYSTEM_CALLS " + ", ".join(f"{{ {a:#x}, {r:#x}, {f:#x} }}" for a, r, f in system if not r & 15) + "\n")
    head.append(f"#define BLOCK_SIZE {len(blocks[1]):#x}u\n#define LANGUAGE {language}u\n#define GRADATION {NORMAL}u\n")

    def one(name: str, shot: dict[str, int]) -> Path:
        source = folder / name / "xzscreens"
        source.mkdir(parents=True)
        for path in (ROOT / "plugin" / "xzlook" / "menu.c", ROOT / "plugin" / "xzlook" / "menu.h", SIM / "xzscreens" / "screens.c"):
            shutil.copy(path, source)
        (folder / name / "filmlook").mkdir()
        shutil.copy(ROOT / "plugin" / "filmlook" / "film_looks.h", folder / name / "filmlook")
        (source / "entry.S").write_text(entry)
        (source / "camera.h").write_text("".join(head) + "".join(f"#define {k} ({v})\n" for k, v in shot.items()))
        (source / "plugin.toml").write_text('hooks = ["menu_item_find", "menu_name_find", "gui_label_text"]\n')
        arch = plugin.arch_dir("xz1")
        return plugin.link(source, folder / name / "out", TOOLCHAIN, plugin.target(arch), arch=arch, extra_ldflags=(
            "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place", "-Wl,--wrap=oly_hook_install",
            *(f"-Wl,--section-start=.fw.{n}=0x{a:x}" for n, (a, _) in memory.items()),
            *(f"-Wl,--defsym=camera_{n}=0x{n}" for n in called)))

    return {name: one(name, shot) for name, shot in shots.items()}


def run(elf: Path) -> Image.Image:
    options = [x for r in REGIONS for x in ("--memory-alias" if r.count(",") == 2 else "--memory-region", r)]
    done = subprocess.run([TOOLCHAIN.tool("run"), *options, str(elf)], check=False, capture_output=True, timeout=60)
    if done.returncode:
        raise RuntimeError(f"check {done.returncode} (sim/xzscreens/screens.c)\n{done.stderr.decode(errors='replace')}")
    return draw(done.stdout, (elf.parents[2] / "more.bin").read_bytes())


def draw(out: bytes, block: bytes) -> Image.Image:
    """Does the drawing requests that screens.c wrote out."""
    count = struct.unpack_from("<I", out)[0]
    loads = [struct.unpack_from("<3I", out, 4 + 12 * i) for i in range(count)]
    place = 4 + 12 * count
    palette = np.frombuffer(out, np.uint8, 1024, place).reshape(256, 4)
    count = struct.unpack_from("<I", out, place + 1024)[0]
    place += 1028

    def picture(address: int) -> np.ndarray:
        for ram, start, size in loads:
            if ram <= address < ram + size:
                return unpack(block[start + address - ram : start + size])
        raise ValueError(f"no picture at {address:#x}")

    frames: dict[int, np.ndarray] = {}
    for i in range(count):
        op, target, x, y, source, from_x, from_y, w, h, flags = struct.unpack_from("<H2xI6x2h2xI6x4H2xI", out, place + REQUEST * i)
        colours = np.frombuffer(out, np.uint16, 4, place + REQUEST * i + 0x2C)
        area = frames.setdefault(target, np.zeros((HEIGHT, WIDTH), np.uint8))[y:, x:]
        if op == FILL:
            area[:h, :w] = source & 0xFF
        elif op == COPY:
            area[:h, :w] = frames[source][from_y : from_y + h, from_x : from_x + w]
        else:
            assert op == PICTURE and x >= 0 and y >= 0 and flags in (0, 4) and (from_x, from_y, w, h) == (0, 0, 0, 0)
            new = picture(source)
            new = (colours[new] if flags else new)[: area.shape[0], : area.shape[1]]
            area = area[: new.shape[0], : new.shape[1]]
            area[new != 0] = new[new != 0]
    # behind the layer is a black picture; opacity is 0 to 15
    pixels = palette[frames[FRAME]].astype(int)
    return Image.fromarray(((pixels[..., :3] * pixels[..., 3:] + 7) // 15).astype(np.uint8))


def unpack(data: bytes) -> np.ndarray:
    """A picture of the firmware: 10 bits height - 1, 2 not used, 10 bits width - 1, 2 not used, a byte for the format. 7: a byte a
    pixel. The others have 4 colours, in runs. 1: 4 bits a run, low half of a byte first, the colour above the length - 1. 9 (the
    letters): 8 bits a run, the same way."""
    height, width = ((data[0] | data[1] << 8) & 0x3FF) + 1, ((data[1] >> 4 | data[2] << 4) & 0x3FF) + 1
    kind, body = data[3], data[4:]
    if kind == 7:
        return np.frombuffer(body, np.uint8, width * height).reshape(height, width)
    assert kind in (1, 9), kind
    pixels, place = bytearray(), 0
    while len(pixels) < width * height:
        if kind == 9:
            run = body[place]
            pixels += bytes([run >> 6]) * ((run & 63) + 1)
        else:
            run = body[place // 2] >> 4 * (place & 1) & 15
            pixels += bytes([run >> 2]) * ((run & 3) + 1)
        place += 1
    assert len(pixels) == width * height
    return np.frombuffer(pixels, np.uint8).reshape(height, width)


def menus(folder: Path, language: int = ENGLISH) -> dict[str, Image.Image]:
    return {name: run(elf) for name, elf in build(folder, SHOTS, language).items()}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--japanese", action="store_true", help="the camera's own texts in Japanese, to compare with photos")
    parser.add_argument("--out", type=Path, default=IMAGES)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        for name, picture in menus(Path(folder), JAPANESE if args.japanese else ENGLISH).items():
            picture.save(args.out / name, optimize=True)
            print(args.out / name)


if __name__ == "__main__":
    main()
