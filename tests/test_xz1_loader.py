"""The XZ-1 loader edits (cameras/xz1/loader/flash.toml) against the stock 1.5 image: the bytes they
replace are the ones the analysis was done on, the hook comes after the update check and the section
copy, the stub lies in the copied section, and the plugin's room in the image is blank.

Static only: nothing here has run on the camera (docs/notes/xz1/README.md)."""

import os
import tomllib
from pathlib import Path

import pytest
from conftest import ROOT

from olyfw import cameras, container, image

CAM = cameras.load("xz1")
STOCK = Path(os.environ.get("XZ1_STOCK") or ROOT.parent / CAM.stock_folder / CAM.stock_file)
needs_stock = pytest.mark.skipif(not STOCK.is_file(), reason="no stock XZ-1 image (set $XZ1_STOCK)")
EDITS = tomllib.loads(CAM.loader_edits.read_text(encoding="utf-8"))["edit"]
UPDATE_CHECK = 0x6ED05A01  # FUN_6ed33f61 is called here: the key check that starts a card update
COPY = (0x6F03B000, 0x6F4B5E0C)  # the section USTART1 copies from flash to RAM, before the hook
GAP_END = 0x6F663000  # where USTART4's overlay starts


@pytest.fixture(scope="module")
def block0():
    data = STOCK.read_bytes()
    assert len(data) == CAM.stock_size and image.sha256(data) == CAM.stock_sha256
    return container.unpack(data).blocks[0].body


@needs_stock
def test_edits_replace_the_stock_bytes_that_were_analysed(block0):
    for e in EDITS:
        a, n = e["address"], len(bytes.fromhex(e["replacement"]))
        assert e["block"] == "main-code-01"
        assert image.sha256(block0[a - CAM.base:a - CAM.base + n]) == e["original_sha256"], hex(a)


@needs_stock
def test_edits_do_not_overlap():
    spans = sorted((e["address"], e["address"] + len(bytes.fromhex(e["replacement"]))) for e in EDITS)
    assert all(a[1] <= b[0] for a, b in zip(spans, spans[1:]))


@needs_stock
def test_the_hook_is_a_call_after_the_update_check_and_the_stub_is_in_the_copied_section(block0):
    hook = next(e for e in EDITS if len(bytes.fromhex(e["replacement"])) == 7)
    stub = next(e for e in EDITS if len(bytes.fromhex(e["replacement"])) > 7)
    assert hook["address"] > UPDATE_CHECK
    assert bytes.fromhex(hook["replacement"])[0] == 0xDD  # call (d32,PC),regs,frame
    assert block0[hook["address"] - CAM.base] == 0xDD  # the stock instruction is one too
    rel = int.from_bytes(bytes.fromhex(hook["replacement"])[1:5], "little", signed=True)
    assert hook["address"] + rel == stub["address"]  # the call goes to the stub's first byte
    assert COPY[0] <= stub["address"] and stub["address"] + len(bytes.fromhex(stub["replacement"])) <= COPY[1]


@needs_stock
def test_the_plugin_room_is_blank_in_the_stock_image(block0):
    lo, hi = CAM.plugin_load, CAM.plugin_load + CAM.plugin_region + 0x4000  # plus the loader's stack
    assert COPY[1] <= lo and hi <= GAP_END
    assert block0[lo - CAM.base:hi - CAM.base] == b"\xff" * (hi - lo)


@needs_stock
def test_flash_source_address_follows_the_images_own_copy(block0):
    # USTART1's second flash_copy: RAM 0x6F03B000 comes from flash 0x80419C00; the same offset gives the plugin's.
    src = 0x80419C00 + (CAM.plugin_load - COPY[0])
    assert src == 0x80060000 + 0x20 + (CAM.plugin_load - CAM.base)
