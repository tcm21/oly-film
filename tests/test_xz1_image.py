"""The XZ-1 plugin runtime (cameras/xz1/arch) and image builder, checked without a camera: the API table
parses and names code in the stock image, the hello plugin builds, and the image differs from stock in
the loader's two edits and the plugin's room only, and reads back.

Static only: nothing here has run on the camera (docs/notes/xz1/README.md)."""

import os
import struct
import tomllib
from pathlib import Path

import pytest
from conftest import ROOT, TOOLCHAIN, needs_toolchain

from olyfw import cameras, container, fwapi, image, plugin

CAM = cameras.load("xz1")
ARCH = plugin.arch_dir("xz1")
STOCK = Path(os.environ.get("XZ1_STOCK") or ROOT.parent / CAM.stock_folder / CAM.stock_file)
needs_stock = pytest.mark.skipif(not STOCK.is_file(), reason="no stock XZ-1 image (set $XZ1_STOCK)")
COPY_END = 0x6F4B5E0C  # the code in RAM when the loader runs ends here (loader/README: USTART1's copy)


def test_target_matches_camera_toml():
    t = plugin.target(ARCH)
    assert (t.model, t.load, t.max_size) == ("XZ-1", CAM.plugin_load, CAM.plugin_region)
    assert f"ORIGIN = 0x{t.load + plugin.HEADER_SIZE:X}" in (ARCH / "link.ld").read_text()


def test_firmware_table_parses_and_stays_in_the_code():
    api = fwapi.load(ARCH / "firmware.toml")
    names = {f.name for f in api.functions}
    assert {"dbg_puts", "sprintf", "OlyTaskCreate", "OlyTaskSleep", "fat_load_file", "fat_save_file"} <= names
    for f in api.functions:
        assert CAM.base <= f.address < COPY_END, f.name


def test_the_loaders_own_symbols_agree_with_the_table():
    """loader.ld and firmware.toml name the same functions at the same addresses."""
    ld = (CAM.dir / "loader" / "loader.ld").read_text().lower()
    table = {f.name: f.address for f in fwapi.load(ARCH / "firmware.toml").functions}
    for name in ("OlyTaskSleep", "OlyTaskCreate", "fat_load_file", "irq_mask", "dcache_purge_all"):
        assert f"{name.lower()} = 0x{table[name]:x};" in ld, name


@needs_stock
@needs_toolchain
def test_image_changes_only_the_edits_and_the_plugin(tmp_path):
    stock = STOCK.read_bytes()
    payload = plugin.build(ROOT / "plugin" / "hello", tmp_path, TOOLCHAIN, ARCH).read_bytes()
    assert payload[:4] == b"FNL2" and struct.unpack_from("<2I", payload, 4) == (CAM.plugin_load, len(payload))
    assert payload[0x14:0x1C] == b"XZ-1\0\0\0\0"
    out, report = image.build(stock, payload, CAM)
    a, b = container.unpack(stock), container.unpack(out)
    assert len(out) == len(stock)
    assert [x.body for x in a.blocks[1:]] == [x.body for x in b.blocks[1:]]  # only block 0 changes
    x, y = a.blocks[0].body, b.blocks[0].body
    spans = [(CAM.plugin_load - CAM.base, len(payload))]
    for e in tomllib.loads(CAM.loader_edits.read_text(encoding="utf-8"))["edit"]:
        spans.append((e["address"] - CAM.base, len(bytes.fromhex(e["replacement"]))))
    diff = [i for i in range(len(x)) if x[i] != y[i]]
    assert diff and all(any(s <= i < s + n for s, n in spans) for i in diff)
    assert y[spans[0][0]:spans[0][0] + len(payload)] == payload
    assert any(line.startswith("flash loader") for line in report)
