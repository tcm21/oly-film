"""FILMFX.BIN packing (olyfw/plugin.py pack_elf).

Derived from fovea `tests/test_payload.py` (MIT, Josef Gajdusek; see NOTICE.md)."""

import struct

import pytest

from olyfw import plugin
from olyfw.plugin import HEADER_SIZE, MAGIC, BuildError

EP2 = plugin.target()
LOAD = EP2.load
MAX_SIZE = EP2.max_size
BASE = LOAD + HEADER_SIZE


def make_elf(
    entry: int, segments: list[tuple[int, bytes, int]], machine: int = 89
) -> bytes:
    """Minimal ELF32 LE MN10300 executable with PT_LOAD segments (vaddr, data, memsz)."""
    phoff = 52
    data_off = phoff + 32 * len(segments)
    ehdr = struct.pack(
        "<4s5B7x2H5I6H",
        b"\x7fELF",
        1,
        1,
        1,
        0,
        0,
        2,
        machine,
        1,
        entry,
        phoff,
        0,
        0,
        52,
        32,
        len(segments),
        40,
        0,
        0,
    )
    phdrs, blobs = b"", b""
    for vaddr, data, memsz in segments:
        phdrs += struct.pack(
            "<8I", 1, data_off + len(blobs), vaddr, vaddr, len(data), memsz, 7, 4
        )
        blobs += data
    return ehdr + phdrs + blobs


def pack(elf: bytes) -> bytes:
    return plugin.pack_elf(elf, EP2)


def test_pack_layout():
    code = bytes(range(1, 11))
    image = pack(make_elf(BASE + 4, [(BASE, code, 0x100)]))
    magic, load, size, entry, checksum, model = struct.unpack_from("<5I8s", image)
    assert (magic, load, size, entry, model) == (
        MAGIC, LOAD, HEADER_SIZE + 12, HEADER_SIZE + 4, b"E-P2\0\0\0\0")
    assert image[:4] == b"FNL2"
    assert image[HEADER_SIZE:] == code + bytes(2)
    assert checksum == sum(struct.unpack("<3I", image[HEADER_SIZE:])) & 0xFFFFFFFF


def test_pack_fills_gaps_between_segments():
    image = pack(make_elf(BASE, [(BASE + 8, b"\xaa" * 4, 4), (BASE, b"\x01" * 4, 4)]))
    assert image[HEADER_SIZE:] == b"\x01" * 4 + bytes(4) + b"\xaa" * 4


def test_pack_rejects_wrong_link_address():
    with pytest.raises(BuildError, match="load address"):
        pack(make_elf(LOAD, [(LOAD, bytes(8), 8)]))


def test_pack_rejects_other_cpu():
    with pytest.raises(BuildError, match="not an E-P2 plugin"):
        pack(make_elf(BASE, [(BASE, bytes(8), 8)], machine=40))


def test_pack_rejects_bss_into_loader_stack():
    with pytest.raises(BuildError, match="payload region"):
        pack(make_elf(BASE, [(BASE, bytes(8), MAX_SIZE)]))


def test_pack_rejects_entry_outside_the_code():
    with pytest.raises(BuildError, match="entry point"):
        pack(make_elf(BASE + 8, [(BASE, bytes(8), 8)]))
