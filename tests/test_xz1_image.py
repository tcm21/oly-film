"""The XZ-1 plugin runtime (cameras/xz1/arch) and image builder, checked without a camera: the API table
parses and names code in the stock image, the plugins build, and the image differs from stock in
the loader's two edits and the plugin's room only, and reads back.

The image functions in the table are static only (docs/notes/xz1/README.md)."""

import os
import re
import struct
import tomllib
from pathlib import Path

import pytest
from conftest import ROOT, TOOLCHAIN, needs_toolchain

from olyfw import cameras, check, container, fwapi, image, plugin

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


def test_the_hook_code_is_the_ep2s():
    """Only comments and names differ, so the simulator tests of the E-P2's hooks.c (test_ep2_sim.py) speak for it."""
    code = [re.sub(r"/\*.*?\*/|\s+", " ", (plugin.arch_dir(cam) / "hooks.c").read_text(), flags=re.S)
            .replace("OLY_EP2_", "OLY_XZ1_").split() for cam in ("ep2", "xz1")]
    assert code[0] == code[1]


def calls_and_jumps(code: bytes, base: int) -> dict[int, list[tuple[int, int, int | None]]]:
    """Every byte pattern of a CALL, JMP or branch by its target: (address, register mask, frame), None for no CALL."""
    out: dict[int, list[tuple[int, int, int | None]]] = {}
    for i in range(len(code) - 7):
        op = code[i]
        if op in (0xDD, 0xDC):
            size = 5
        elif op in (0xCD, 0xCC):
            size = 3
        elif 0xC0 <= op <= 0xCA:
            size = 2
        else:
            continue
        target = base + i + int.from_bytes(code[i + 1:i + size], "little", signed=True)
        call = (code[i + size], code[i + size + 1]) if op in (0xDD, 0xCD) else (0, None)
        out.setdefault(target, []).append((base + i, *call))
    return out


@needs_stock
def test_functions_and_hooks_against_the_stock_code():
    """Register list and frame of each function are those of all its CALLs; a hook's span holds the declared bytes
    and nothing jumps into it."""
    code = container.unpack(STOCK.read_bytes()).blocks[0].body
    to = calls_and_jumps(code, CAM.base)
    functions = fwapi.load(ARCH / "firmware.toml").functions
    assert {f.name for f in functions if f.hook} >= {"img_exec", "img_curve_build", "img_curve_build89"}
    for f in functions:
        mask = sum({"d2": 0x80, "d3": 0x40, "a2": 0x20, "a3": 0x10}[r] for r in f.saves)
        calls = {(regs, frame) for _, regs, frame in to.get(f.address, []) if frame is not None}
        assert calls <= {(mask, f.frame)}, f.name
        if f.hook:
            assert calls, f.name
            off, n = f.address - CAM.base, len(f.hook.relocate)
            assert code[off:off + n] == f.hook.relocate, f.name
            assert not any(to.get(f.address + k) for k in range(1, n)), f.name


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("name", ["hello", "xzlook"])
def test_image_changes_only_the_edits_and_the_plugin(tmp_path, name):
    stock = STOCK.read_bytes()
    payload = plugin.build(ROOT / "plugin" / name, tmp_path, TOOLCHAIN, ARCH).read_bytes()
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


@needs_stock
@needs_toolchain
def test_check_passes_a_good_image_and_refuses_others(tmp_path, capsys):
    stock = STOCK.read_bytes()
    payload = plugin.build(ROOT / "plugin" / "xzlook", tmp_path, TOOLCHAIN, ARCH).read_bytes()
    good = image.build(stock, payload, CAM)[0]
    check.run_plain(good, stock, payload, CAM)
    assert capsys.readouterr().out.endswith("ok\n")
    fw = container.unpack(good)

    def altered(block, at):
        bodies = [bytearray(b.body) for b in fw.blocks]
        bodies[block][at] ^= 1
        return container.pack(container.Firmware([container.Block(b.header, bytes(x)) for b, x in zip(fw.blocks, bodies)]))

    edit = tomllib.loads(CAM.loader_edits.read_text(encoding="utf-8"))["edit"][0]["address"]
    for bad, why in ((stock, "is not in the image"),
                     (altered(0, edit - CAM.base), "loader at"),
                     (altered(0, CAM.plugin_load - CAM.base + 100), "plugin at"),
                     (altered(0, CAM.plugin_load - CAM.base + len(payload)), "block 0 differs"),
                     (altered(1, 100), "block 1 differs")):
        with pytest.raises(SystemExit, match=why):
            check.run_plain(bad, stock, payload, CAM)
