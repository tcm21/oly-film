"""The film-look firmware image (the E-P2 1.3 one so far), built from the stock image in three steps:

1. The FLASH loader (cameras/<id>/loader/flash.toml): copies the plugin from the image to RAM at boot.
2. The labels and lists of the FILM LOOK and FILM GRAIN rows (menurow.py); the plugin puts the rows on the Picture Mode pages.
3. The plugin, inside the image at its run address 0x6F4F0000, in a gap the boot copy skips.

The stock image is not part of this repository: it is passed in by path and checked by its sha256.
"""

import hashlib
import struct
import tomllib
from pathlib import Path

from . import cameras, container, menurow

ROOT = Path(__file__).resolve().parents[1]
# The menu-row step is camera specific code; a camera without an entry here has no image builder yet.
MENU_STEPS = {"ep2": menurow}
# The E-P2's numbers, kept as module names for olyfw.check and the tests; build() takes the camera.
EP2 = cameras.load("ep2")
STOCK_SHA256 = EP2.stock_sha256
B = EP2.base  # run address of block 0 (main-code-01)
LOAD, REGION = EP2.plugin_load, EP2.plugin_region  # the plugin's run address and room (cameras/ep2/arch/target.toml)


class ImageError(Exception):
    pass


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def flash_loader(b0: bytearray, stock0: bytes, cam: cameras.Camera = EP2) -> int:
    B = cam.base
    edits = tomllib.loads(cam.loader_edits.read_text(encoding="utf-8"))["edit"]
    written = 0
    for e in edits:
        a, data = e["address"], bytes.fromhex(e["replacement"])
        if e["block"] != "main-code-01" or sha256(stock0[a - B:a - B + len(data)]) != e["original_sha256"]:
            raise ImageError(f"loader edit at 0x{a:08X}: stock bytes differ")
        if b0[a - B:a - B + len(data)] != stock0[a - B:a - B + len(data)]:
            raise ImageError(f"loader edit at 0x{a:08X} overlaps an earlier edit")
        b0[a - B:a - B + len(data)] = data
        written += len(data)
    return written


def embed_plugin(b0: bytearray, payload: bytes, cam: cameras.Camera = EP2) -> None:
    B, LOAD, REGION = cam.base, cam.plugin_load, cam.plugin_region
    if payload[:4] != b"FNL2" or struct.unpack_from("<2I", payload, 4) != (LOAD, len(payload)):
        raise ImageError(f"the plugin is not a FILMFX.BIN for 0x{LOAD:08X}")
    if len(payload) > REGION:
        raise ImageError(f"the plugin is {len(payload)} B, the room is {REGION} B")
    if b0[LOAD - B:LOAD - B + REGION] != b"\xff" * REGION:
        raise ImageError("the plugin's room in the image is not empty")
    b0[LOAD - B:LOAD - B + len(payload)] = payload


def build(stock_bin: bytes, payload: bytes, cam: cameras.Camera = EP2) -> tuple[bytes, list[str]]:
    """The flashable image (cam.update_file) and a report."""
    if len(stock_bin) != cam.stock_size or sha256(stock_bin) != cam.stock_sha256:
        raise ImageError(f"not the stock {cam.name} image ({cam.stock_file})")
    fw = container.unpack(stock_bin)
    if fw.blocks[0].header.type_sig != b"OE":
        raise ImageError("block 0 is not the main code")
    stock = [b.body for b in fw.blocks]
    bodies = [bytearray(b) for b in stock]
    report = [f"flash loader: {flash_loader(bodies[0], stock[0], cam)} B"]
    if cam.id in MENU_STEPS:  # a camera without one gets the loader and the plugin only
        report += MENU_STEPS[cam.id].apply(bodies[0], bodies[1])
    embed_plugin(bodies[0], payload, cam)
    report.append(f"plugin: {len(payload)} B at {cam.plugin_load:08X}, sha256 {sha256(payload)}")
    out = container.pack(container.Firmware(
        [container.Block(b.header, bytes(body)) for b, body in zip(fw.blocks, bodies)]))
    if len(out) != len(stock_bin) or [b.body for b in container.unpack(out).blocks] != bodies:
        raise ImageError("the repacked image does not read back")  # unpack also checks every checksum
    return out, report
