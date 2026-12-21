"""Olympus firmware `.BIN` container: blocks, scrambling, checksums, unpack and pack.

Derived from fovea `py/fovea/firmware.py` (MIT, Josef Gajdusek; see NOTICE.md), cut down to what the
E-P2 image builder needs.

Every block is `<head><body><tail>`. Head and tail are the same 32-byte structure, except that the
head checksum is zero and the tail carries the block checksum. Integers are little-endian::

    | Off | Size | Field                                   |
    |-----|------|-----------------------------------------|
    | 00  | 2    | block type signature, e.g. b"OE"        |
    | 02  | 2    | model signature                         |
    | 04  | 4    | unknown1                                |
    | 08  | 4    | load address (header value)             |
    | 0C  | 4    | body length                             |
    | 10  | 2    | version, BCD (0x1300 = v1.3)            |
    | 12  | 2    | unknown2                                |
    | 14  | 2    | flags (content type, scrambling)        |
    | 16  | 6    | unknown3                                |
    | 1C  | 4    | checksum                                |

The checksum is the negated 32-bit wrapping sum of the little-endian u32 words of head + unscrambled
body + tail, the tail's checksum field excluded. Scrambling is not encryption: every body byte is
XORed with 0xFF and the bytes of each 16-byte chunk are permuted.
"""

import struct
import sys
from array import array
from dataclasses import dataclass, field

HEAD_TAIL_SIZE = 32
_STRUCT = struct.Struct("<2s2s4sII H2sH6sI")
FLAGS_CODE_UNSCRAMBLED = 0x0000

# SCRAMBLE_ORDER[i] is the plain byte index stored at scrambled index i.
SCRAMBLE_ORDER = (2, 0, 3, 1, 5, 7, 4, 6, 11, 10, 9, 8, 14, 12, 13, 15)
UNSCRAMBLE_ORDER = tuple(SCRAMBLE_ORDER.index(i) for i in range(16))
_XOR_FF = bytes(b ^ 0xFF for b in range(256))


class FirmwareFormatError(ValueError):
    pass


def _permute(data: bytes, order: tuple[int, ...]) -> bytes:
    if len(data) % 16:
        raise ValueError(f"data length {len(data)} is not a multiple of 16")
    out = bytearray(len(data))
    for dst, src in enumerate(order):
        out[dst::16] = data[src::16]
    return bytes(out).translate(_XOR_FF)


def scramble(data: bytes) -> bytes:
    return _permute(data, SCRAMBLE_ORDER)


def unscramble(data: bytes) -> bytes:
    return _permute(data, UNSCRAMBLE_ORDER)


def checksum(data: bytes) -> int:
    if len(data) % 4:
        raise ValueError(f"data length {len(data)} is not a multiple of 4")
    words = array("I", data)
    if sys.byteorder == "big":
        words.byteswap()
    return -sum(words) & 0xFFFFFFFF


@dataclass(frozen=True)
class BlockHeader:
    """Head/tail fields of a block, without the derived body length and checksum."""

    type_sig: bytes
    model_sig: bytes
    unknown1: bytes
    load_address: int
    version: int
    unknown2: bytes
    flags: int
    unknown3: bytes

    @property
    def scrambled(self) -> bool:
        return self.flags != FLAGS_CODE_UNSCRAMBLED

    def encode(self, length: int, check: int) -> bytes:
        return _STRUCT.pack(self.type_sig, self.model_sig, self.unknown1, self.load_address, length,
                            self.version, self.unknown2, self.flags, self.unknown3, check)

    @classmethod
    def decode(cls, raw: bytes) -> tuple["BlockHeader", int, int]:
        """(header, body length, checksum) of a 32-byte head or tail."""
        t, m, u1, load, length, version, u2, flags, u3, check = _STRUCT.unpack(raw)
        return cls(t, m, u1, load, version, u2, flags, u3), length, check


@dataclass
class Block:
    header: BlockHeader
    body: bytes
    """Unscrambled body."""

    def pack(self) -> bytes:
        head = self.header.encode(len(self.body), 0)
        tail = self.header.encode(len(self.body), checksum(head + self.body + head[:-4]))
        return head + (scramble(self.body) if self.header.scrambled else self.body) + tail


@dataclass
class Firmware:
    blocks: list[Block] = field(default_factory=list)


def unpack(data: bytes) -> Firmware:
    """Split a `.BIN` into blocks with unscrambled bodies, verifying every checksum."""
    fw, offset = Firmware(), 0
    while offset < len(data):
        head = data[offset:offset + HEAD_TAIL_SIZE]
        if len(head) != HEAD_TAIL_SIZE:
            raise FirmwareFormatError(f"truncated block head at 0x{offset:x}")
        header, length, head_check = BlockHeader.decode(head)
        if head_check:
            raise FirmwareFormatError(f"block head at 0x{offset:x} has a non-zero checksum")
        start = offset + HEAD_TAIL_SIZE
        tail = data[start + length:start + length + HEAD_TAIL_SIZE]
        if len(tail) != HEAD_TAIL_SIZE:
            raise FirmwareFormatError(f"block at 0x{offset:x} runs past the end of the file")
        if tail[:-4] != head[:-4]:
            raise FirmwareFormatError(f"block head and tail at 0x{offset:x} differ")
        body = data[start:start + length]
        if header.scrambled:
            body = unscramble(body)
        stored = BlockHeader.decode(tail)[2]
        if checksum(head + body + tail[:-4]) != stored:
            raise FirmwareFormatError(f"block at 0x{offset:x}: checksum mismatch")
        fw.blocks.append(Block(header, body))
        offset = start + length + HEAD_TAIL_SIZE
    return fw


def pack(fw: Firmware) -> bytes:
    return b"".join(b.pack() for b in fw.blocks)
