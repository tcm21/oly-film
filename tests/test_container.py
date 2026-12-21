"""The firmware `.BIN` container (olyfw/container.py): scrambling, checksums, unpack and pack.

Derived from fovea `tests/test_firmware.py` (MIT, Josef Gajdusek; see NOTICE.md)."""

import os

import pytest
from conftest import stock_image

from olyfw.container import (
    HEAD_TAIL_SIZE,
    Block,
    BlockHeader,
    Firmware,
    FirmwareFormatError,
    pack,
    scramble,
    unpack,
    unscramble,
)


def test_scramble_known_vector():
    # Each 4-byte group is permuted: plain 0123 4567 89ab cdef
    # is stored as 2031 5746 ba98 ecdf, then XORed with 0xFF.
    plain = bytes(range(16)) * 2
    stored = bytes.fromhex("02000301050704060b0a09080e0c0d0f") * 2
    expected = bytes(b ^ 0xFF for b in stored)
    assert scramble(plain) == expected
    assert unscramble(expected) == plain


def make_firmware() -> Firmware:
    return Firmware([
        Block(BlockHeader(type_sig=b"OE", model_sig=bytes.fromhex("0860"), load_address=0x402C0000,
                          version=0x1600, flags=0x0100, unknown1=bytes.fromhex("01020304"),
                          unknown2=bytes.fromhex("0506"), unknown3=bytes.fromhex("a1a2a3a4a5a6")),
              os.urandom(256)),
        Block(BlockHeader(type_sig=b"OM", model_sig=bytes.fromhex("0860"), load_address=0,
                          version=0x0001, flags=0x0000, unknown1=bytes(4), unknown2=bytes(2),
                          unknown3=bytes(6)),
              os.urandom(64)),
    ])


def test_unknown_fields_round_trip():
    firmware = make_firmware()
    packed = pack(firmware)
    head = packed[:HEAD_TAIL_SIZE]
    assert head[0x04:0x08] == bytes.fromhex("01020304")
    assert head[0x12:0x14] == bytes.fromhex("0506")
    assert head[0x14:0x16] == bytes.fromhex("0001")
    assert head[0x16:0x1C] == bytes.fromhex("a1a2a3a4a5a6")
    assert unpack(packed) == firmware


def test_flags_zero_is_stored_unscrambled():
    firmware = make_firmware()
    packed = pack(firmware)
    second = packed[2 * HEAD_TAIL_SIZE + 256:]
    assert second[HEAD_TAIL_SIZE:HEAD_TAIL_SIZE + 64] == firmware.blocks[1].body
    assert packed[HEAD_TAIL_SIZE:HEAD_TAIL_SIZE + 256] != firmware.blocks[0].body


def test_bad_checksum_rejected():
    packed = bytearray(pack(make_firmware()))
    packed[2 * HEAD_TAIL_SIZE + 256 - 1] ^= 0x01
    with pytest.raises(FirmwareFormatError, match="checksum"):
        unpack(bytes(packed))


def test_head_tail_mismatch_rejected():
    packed = bytearray(pack(make_firmware()))
    packed[HEAD_TAIL_SIZE + 256 + 0x08] ^= 0x01
    with pytest.raises(FirmwareFormatError, match="differ"):
        unpack(bytes(packed))


def test_truncated_rejected():
    packed = pack(make_firmware())
    with pytest.raises(FirmwareFormatError, match="past the end"):
        unpack(packed[:-1])
    with pytest.raises(FirmwareFormatError, match="truncated"):
        unpack(packed + bytes(4))


def test_stock_round_trip():
    assert pack(unpack(stock_image())) == stock_image()


def test_modified_body_repacks_with_new_checksum():
    original = stock_image()
    firmware = unpack(original)
    byte_index = 0x1234
    block = firmware.blocks[0]
    body = bytearray(block.body)
    body[byte_index] ^= 0x5A
    block.body = bytes(body)

    packed = pack(firmware)
    assert len(packed) == len(original)
    # Verifies all checksums and that the change survives scrambling.
    assert unpack(packed).blocks[0].body == block.body

    chunk = HEAD_TAIL_SIZE + byte_index // 16 * 16
    checksum = HEAD_TAIL_SIZE + len(body) + HEAD_TAIL_SIZE - 4
    assert packed[:chunk] == original[:chunk]
    assert packed[chunk + 16:checksum] == original[chunk + 16:checksum]
    assert packed[checksum + 4:] == original[checksum + 4:]
    changed = [a != b for a, b in zip(packed[chunk:chunk + 16], original[chunk:chunk + 16])]
    assert sum(changed) == 1
    assert packed[checksum:checksum + 4] != original[checksum:checksum + 4]
