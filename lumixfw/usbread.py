"""gf1usb: read-only backup of a Panasonic Lumix GF1's flash over USB.

    uv run --group usb gf1usb info
    uv run --group usb gf1usb read [--out FILE] [--stock GF1__122.bin]
    uv run gf1usb compare DUMP --stock GF1__122.bin

The camera must be in service mode: battery full, SD card in, mode dial on P, drive lever on SINGLE, DISPLAY and
AF/AE LOCK held while switching on; then plug in USB. It ends when the camera is switched off. While in it, do not
press PLAYBACK and then AF/AE LOCK + UP: that cancels the initial settings for good.

Only one command is ever sent: 0x5C, which copies memory into a reply of 1,024 bytes. The camera does not check its
range, and the commands next to it write, so `FlashReader.block` is the only way in and takes whole blocks of the
flash only. Evidence: docs/notes/gf1/10-recovery.md, "Backup over USB".
"""

import argparse
import hashlib
import struct
import time
from collections.abc import Callable, Iterable
from pathlib import Path

from . import patch as gf1

VID, PID = 0x04DA, 0x2370
INTERFACE_CLASS = (0xFF, 0xA0, 0xB0)
EP_OUT, EP_IN = 0x01, 0x82

FLASH, SIZE, BLOCK = 0x40000000, 0x800000, 0x400
READ_MEMORY = 0x5C
REPLY = BLOCK + 6
TO_CAMERA, TO_HOST = 0, 1  # wIndex of the vendor request before each direction (FUN_400cea53)
TRIES = 6
TIMEOUT = 2000  # ms
# Between a request and the announcement of the read. The camera drops an announcement that comes before it has
# handled the request, and then never replies. Measured on a GF1: 0 ms fails mostly, 5 ms never did.
SETTLE = 0.01

MODEL = 0xB3  # header word at gf1.MODEL
# What a camera changes itself, so a dump may differ from Panasonic's file there.
OWN = [(0x760000, 0x7F6E00), (0x7FC000, 0x800000)]
# Characters of a font, erased once by the camera itself (FUN_400c7095) when the setting word is one of these.
FONT, FONT_WORD, FONT_ERASED = (0x740000, 0x750000), (0x7F02FA, 0x7F22FA), (0x100, 1)


class UsbError(Exception):
    pass


def request(offset: int) -> bytes:
    """The 16-byte frame that asks for the flash block at `offset`."""
    if offset % BLOCK or not 0 <= offset < SIZE:
        raise ValueError(f"{offset:#x} is not a block of the flash")
    start = FLASH + offset
    f = bytearray(16)
    f[0:4] = 0x08, 0, 0xFF, READ_MEMORY
    struct.pack_into("<II", f, 4, start, start + BLOCK)  # the end is not included
    f[14] = sum(f[1:14]) & 0xFF
    return bytes(f)


def payload(reply: bytes) -> bytes:
    """The data of a reply frame; raises if anything about it is wrong."""
    if len(reply) != REPLY:
        raise UsbError(f"reply of {len(reply)} bytes instead of {REPLY}")
    if reply[:4] != b"\x01\x00\xff\x05":
        raise UsbError(f"unexpected reply header {reply[:4].hex()}")
    if sum(reply[1:BLOCK + 4]) & 0xFF != reply[BLOCK + 4]:
        raise UsbError("bad reply checksum")
    return reply[4:BLOCK + 4]


class FlashReader:
    """`dev` is a pyusb device (or the tests' model of one) with the interface claimed."""

    def __init__(self, dev, errors: tuple[type[Exception], ...] = (UsbError,)):
        self.dev = dev
        self.errors = (UsbError, *errors)
        self.retries = 0

    def _announce(self, direction: int) -> None:
        self.dev.ctrl_transfer(0x40, 0, 0, direction, None, TIMEOUT)

    def _once(self, offset: int) -> bytes:
        frame = request(offset)
        self._announce(TO_CAMERA)  # also drops whatever an earlier attempt left behind (FUN_400cea82)
        if self.dev.write(EP_OUT, frame, TIMEOUT) != len(frame):
            raise UsbError("the request was not sent whole")
        time.sleep(SETTLE)
        self._announce(TO_HOST)
        kind = bytes(self.dev.read(EP_IN, 512, TIMEOUT))
        if kind != b"\x01":
            raise UsbError(f"unexpected reply type {kind[:8].hex() or 'none'}")
        self._announce(TO_HOST)  # without it the frame never comes (seen on a GF1)
        # Larger than the reply, so that repeated data shows up as a wrong length.
        return payload(bytes(self.dev.read(EP_IN, 4096, TIMEOUT)))

    def block(self, offset: int) -> bytes:
        for left in reversed(range(TRIES)):
            try:
                return self._once(offset)
            except self.errors as e:
                if not left:
                    raise UsbError(f"block {offset:#x} failed {TRIES} times, last: {e}") from e
                self.retries += 1
                time.sleep(0.02)
        raise AssertionError

    def blocks(self, offsets: Iterable[int], progress: Callable[[int], None] = lambda n: None) -> bytes:
        out = bytearray(SIZE)
        for n, at in enumerate(offsets, 1):
            out[at:at + BLOCK] = self.block(at)
            progress(n)
        return bytes(out)


def identify(reader: FlashReader) -> dict[str, int]:
    """The firmware header; raises unless the camera is a GF1. The later models use the same USB ID."""
    at = gf1.HEADER - gf1.HEADER % BLOCK
    h = gf1.header(bytes(at) + reader.block(at))
    if h["model"] != MODEL:
        raise UsbError(f"not a GF1: model word {h['model']:#x} instead of {MODEL:#x}")
    return h


def differences(a: bytes, b: bytes, step: int = BLOCK) -> list[tuple[int, int]]:
    """Ranges of `step`-sized blocks that differ, joined where they touch."""
    out: list[tuple[int, int]] = []
    for at in range(0, max(len(a), len(b)), step):
        if a[at:at + step] != b[at:at + step]:
            if out and out[-1][1] == at:
                out[-1] = out[-1][0], at + step
            else:
                out.append((at, at + step))
    return out


def dump(reader: FlashReader, progress: Callable[[int], None] = lambda n: None) -> bytes:
    """The whole flash, read twice. A reply does not say which address it is for, so the second pass runs
    backwards: an answer that slipped by one block cannot match in both."""
    total = SIZE // BLOCK
    first = reader.blocks(range(0, SIZE, BLOCK), progress)
    second = reader.blocks(range(SIZE - BLOCK, -1, -BLOCK), lambda n: progress(total + n))
    if bad := differences(first, second):
        raise UsbError("the two passes differ at " + _ranges(bad) + "; nothing saved")
    return first


def _ranges(r: list[tuple[int, int]]) -> str:
    return ", ".join(f"{s:#x} to {e - 1:#x}" for s, e in r[:8]) + (f" and {len(r) - 8} more" if len(r) > 8 else "")


def font_erased(flash: bytes) -> bool:
    """Whether the whole block is empty and the settings are of the kind that makes the camera empty it."""
    return (flash[slice(*FONT)] == b"\xff" * (FONT[1] - FONT[0])
            and any(struct.unpack_from("<H", flash, at)[0] in FONT_ERASED for at in FONT_WORD))


def compare(flash: bytes, stock: bytes) -> tuple[list[tuple[int, int]], list[tuple[int, int]]]:
    """Where a dump differs from the stock image: (where the camera keeps its own data, anywhere else)."""
    own, other = [], []
    keeps = OWN + [FONT] if font_erased(flash) else OWN
    for s, e in differences(flash, stock[:SIZE], 0x200):
        for at in range(s, e, 0x200):
            kind = own if any(a <= at < b for a, b in keeps) else other
            if kind and kind[-1][1] == at:
                kind[-1] = kind[-1][0], at + 0x200
            else:
                kind.append((at, at + 0x200))
    return own, other


def report(flash: bytes, stock: bytes) -> str:
    own, other = compare(flash, stock)
    return (f"differs from the stock file in the camera's own data: {_ranges(own) or 'nowhere'}\n"
            f"differs anywhere else: {_ranges(other) or 'nowhere, as expected'}"
            + ("\nexpected only if the camera has other firmware than this file" if other else ""))


def connect() -> tuple[FlashReader, Callable[[], None]]:
    """The camera in service mode, and a function that lets go of it."""
    try:
        import libusb_package
        import usb.core
        import usb.util
    except ImportError:
        raise UsbError("the USB packages are missing: run with 'uv run --group usb gf1usb ...'")
    found = list(usb.core.find(find_all=True, idVendor=VID, backend=libusb_package.get_libusb1_backend()))
    service = [d for d in found if d.idProduct == PID]
    if not service:
        seen = ", ".join(f"{VID:04x}:{d.idProduct:04x}" for d in found)
        raise UsbError(f"no camera in service mode ({VID:04x}:{PID:04x}); "
                       + (f"found {seen}: connected, but not in service mode" if found else "no Panasonic device found"))
    if len(service) > 1:
        raise UsbError("more than one camera in service mode")
    dev = service[0]
    try:
        # Reading the configuration needs no driver; opening does.
        i = dev[0][(0, 0)]
        kind = (i.bInterfaceClass, i.bInterfaceSubClass, i.bInterfaceProtocol)
        if kind != INTERFACE_CLASS or not {EP_OUT, EP_IN} <= {e.bEndpointAddress for e in i}:
            raise UsbError("the camera's USB interface is not the service one")
        dev.set_configuration()
        usb.util.claim_interface(dev, 0)
    except (usb.core.USBError, NotImplementedError) as e:
        usb.util.dispose_resources(dev)
        raise UsbError(f"cannot open the camera: {e}. On Windows {VID:04x}:{PID:04x} needs the WinUSB driver; "
                       "on Linux, access rights to the device")
    return FlashReader(dev, (usb.core.USBError,)), lambda: usb.util.dispose_resources(dev)


def _progress() -> Callable[[int], None]:
    total, start = 2 * SIZE // BLOCK, time.monotonic()

    def show(n: int) -> None:
        if n % 64 == 0 or n == total:
            left = (time.monotonic() - start) / n * (total - n)
            print(f"\r{n * 100 // total:3d}%  about {left / 60:.1f} min left ", end="" if n < total else "\n", flush=True)
    return show


def main(argv: list[str] | None = None, open_camera=connect) -> None:
    ap = argparse.ArgumentParser(prog="gf1usb", description=__doc__.split("\n\n")[0],
                                 epilog=__doc__.split("\n\n")[2], formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("info", help="read one block and show the firmware version")
    r = sub.add_parser("read", help="save the whole flash, read twice")
    r.add_argument("--out", type=Path, default=Path("out/gf1/flash.bin"))
    r.add_argument("--stock", type=Path, help="GF1__122.bin, to compare with afterwards")
    c = sub.add_parser("compare", help="compare a saved flash with the stock file")
    c.add_argument("dump", type=Path)
    c.add_argument("--stock", type=Path, required=True)
    a = ap.parse_args(argv)
    try:
        # Before the camera is touched: a bad path must not cost a whole read.
        stock = gf1.deframe(a.stock.read_bytes())[:SIZE] if a.cmd != "info" and a.stock else None
        if a.cmd == "compare":
            flash = a.dump.read_bytes()
            if len(flash) != SIZE:
                raise UsbError(f"{a.dump} is {len(flash):#x} bytes, not {SIZE:#x}")
            print(report(flash, stock))
            return
        if a.cmd == "read":
            if a.out.exists():
                raise UsbError(f"{a.out} exists, not overwritten")
            a.out.parent.mkdir(parents=True, exist_ok=True)
        reader, close = open_camera()
        try:
            h = identify(reader)
            print(f"GF1, firmware {h['version'] >> 8}.{h['version'] & 0xFF:02x}, build {h['build']:#x}")
            if h["version"] != 0x122:
                print("note: the read command was only traced in firmware 1.22")
            if a.cmd == "info":
                return
            flash = dump(reader, _progress())
        finally:
            close()
        with a.out.open("xb") as f:
            f.write(flash)
        print(f"{a.out}  sha256 {hashlib.sha256(flash).hexdigest()}  ({reader.retries} retries)")
        print("It holds this camera's serial number and adjustment data: keep a copy, do not share it.")
        if stock:
            print(report(flash, stock))
    except (UsbError, gf1.Gf1Error, OSError) as e:
        raise SystemExit(str(e))


if __name__ == "__main__":
    main()
