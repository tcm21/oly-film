"""The firmware image (olyfw/image.py) built from the stock image around a stand-in payload, then
walked by `olyfw check` (olyfw/check.py): the loader edits, the three menu rows, the embedded
plugin and where the image differs from stock, and what the build refuses: a stock image, loader site, menu
site or plugin that is not as expected. Needs no toolchain."""

import struct
import tomllib

import pytest
from conftest import stock_image

from olyfw import check, container, image, menurow, plugin

PLUGIN_AT = image.LOAD - image.B
LOADER_EDITS = tomllib.loads((image.EP2.loader_edits).read_text(encoding="utf-8"))["edit"]


def plugin_bin(body: bytes, *, magic: int = plugin.MAGIC, load: int = image.LOAD, extra: int = 0) -> bytes:
    """A stand-in FILMFX.BIN around `body`; `extra` falsifies the size in its header."""
    return struct.pack("<5I8s", magic, load, plugin.HEADER_SIZE + len(body) + extra,
                       plugin.HEADER_SIZE, plugin.word_sum(body), b"E-P2") + body


def empty_block() -> bytearray:
    """As much of block 0 as embed_plugin looks at, the plugin's room blank."""
    return bytearray(b"\xff" * (PLUGIN_AT + image.REGION))


def stock_bodies() -> list[bytearray]:
    return [bytearray(b.body) for b in container.unpack(stock_image()).blocks]


def test_image_from_stock_passes_the_menu_check():
    payload = plugin_bin(bytes(range(256)))
    stock = stock_image()
    firmware, _ = image.build(stock, payload)
    assert len(firmware) == len(stock)
    check.run(firmware, stock, payload)


def test_plugin_fills_at_most_its_room():
    b0, payload = empty_block(), plugin_bin(bytes(image.REGION - plugin.HEADER_SIZE))
    image.embed_plugin(b0, payload)
    assert b0[PLUGIN_AT:] == payload


@pytest.mark.parametrize("payload, why", [
    (plugin_bin(bytes(16), magic=0x314C4E46), "not a FILMFX.BIN"),
    (plugin_bin(bytes(16), load=image.LOAD + 4), "not a FILMFX.BIN"),
    (plugin_bin(bytes(16), extra=4), "not a FILMFX.BIN"),
    (plugin_bin(bytes(image.REGION - plugin.HEADER_SIZE + 4)), "the room is"),
], ids=["magic", "load address", "size", "too large"])
def test_a_plugin_that_does_not_fit_is_refused(payload, why):
    b0 = empty_block()
    with pytest.raises(image.ImageError, match=why):
        image.embed_plugin(b0, payload)
    assert b0 == empty_block()


@pytest.mark.parametrize("used", [0, image.REGION - 1], ids=["first byte", "last byte"])
def test_a_used_plugin_room_is_refused(used):
    b0 = empty_block()
    b0[PLUGIN_AT + used] = 0
    with pytest.raises(image.ImageError, match="not empty"):
        image.embed_plugin(b0, plugin_bin(bytes(16)))


def test_a_short_stock_image_is_refused():
    with pytest.raises(image.ImageError, match="not the stock"):
        image.build(bytes(64), plugin_bin(bytes(16)))


def test_a_changed_stock_image_is_refused():
    changed = bytearray(stock_image())
    changed[len(changed) // 2] ^= 1
    with pytest.raises(image.ImageError, match="not the stock"):
        image.build(bytes(changed), plugin_bin(bytes(16)))


@pytest.mark.parametrize("edit", LOADER_EDITS, ids=lambda e: f"{e['address']:08X}")
def test_a_loader_site_that_is_not_stock_is_refused(edit):
    stock = bytes(stock_bodies()[0])
    last = edit["address"] - image.B + len(bytes.fromhex(edit["replacement"])) - 1
    changed = bytearray(stock)
    changed[last] ^= 1
    with pytest.raises(image.ImageError, match="stock bytes differ"):
        image.flash_loader(bytearray(changed), bytes(changed))
    with pytest.raises(image.ImageError, match="overlaps an earlier edit"):
        image.flash_loader(changed, stock)


@pytest.mark.parametrize("address", [
    0x6F4A5F74,  # screen 1's state count
    0x6F4A5FBC,  # screen 4's state count
    0x6F4984A4,  # screen 1's rows of Shooting Menu 1
    0x6F338430,  # the free area the new tables go into
    0x6F4D5798,  # how many values setting 266 has
    0x6F4D5BF8,  # how many values setting 281 has
    0x6F490E30,  # setting 89's default
], ids=lambda a: f"{a:08X}")
def test_a_menu_site_that_is_not_stock_is_refused(address):
    b0, b1 = stock_bodies()[:2]
    b0[address - menurow.B] ^= 1
    changed = bytes(b0)
    with pytest.raises(AssertionError):
        menurow.apply(b0, b1)
    assert b0 == changed  # nothing of block 0 was written
