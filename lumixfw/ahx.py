"""gf1ahx: recovery file for a Panasonic Lumix GF1 on firmware 1.22. Nothing it makes has run on a camera.

    uv run gf1ahx make --stock GF1__122.bin [--dump flash.bin] [--out out/gf1/GF1.AHX]
    uv run gf1ahx check FILE --stock GF1__122.bin [--dump flash.bin]

Always run `check` on the copy on the card, after taking the card out and putting it back in. The camera takes a
file that was cut off in the middle of a line for a complete one, and then writes rubbish where the rest should be.

The camera looks for A:\\GF1.AHX when it is switched on with DISPLAY and AF/AE LOCK held and the drive lever on
SELF-TIMER, and writes it without asking. Use --dump with that camera's own backup (gf1usb): without it the
camera's settings, what it keeps at 0x760000 (very likely the registered faces) and what it saves at 0x7E0000 are
replaced by Panasonic's blank ones.

Only unchanged firmware goes in, and never under the name GF1E.AHX, which makes the camera overwrite its
adjustment data as well. Evidence: docs/notes/gf1/10-recovery.md.
"""

import argparse
import hashlib
import struct
from pathlib import Path

from . import patch as gf1
from .usbread import MODEL, _ranges, compare

BODY, DATA = gf1.BODY, 16
LINE = 48  # S3, count, address, 16 bytes, checksum, CR LF
END = b"S70500000000FA\r\n"
SIZE = BODY // DATA * LINE + len(END)

# The settings, two copies, and the words both must hold to count as valid (FUN_400c7064): 21 word indexes
# and their values.
SETTINGS = (0x7F0000, 0x7F2000)
MARK_AT, MARK_VALUE, MARKS = 0x4A1304, 0x4A132E, 21
INITIAL = 0x2F8  # RAM 0x74001FAC: 1 once the INITIAL SETTINGS have been made


def encode(body: bytes) -> bytes:
    if len(body) != BODY:
        raise gf1.Gf1Error(f"{len(body):#x} bytes, not a whole flash image ({BODY:#x})")
    out = []
    for at in range(0, BODY, DATA):
        record = struct.pack(">BI", DATA + 5, at) + body[at:at + DATA]
        out.append(b"S3%b%02X\r\n" % (record.hex().upper().encode(), ~sum(record) & 0xFF))
    return b"".join(out) + END


def decode(raw: bytes) -> bytes:
    """The image in a recovery file. Stricter than the camera: every byte must be what `encode` writes."""
    if len(raw) != SIZE:
        raise gf1.Gf1Error(f"{len(raw)} bytes instead of {SIZE}: "
                           + ("cut off, the camera could still take it" if len(raw) < SIZE else "too long"))
    try:
        body = b"".join(bytes.fromhex(raw[i + 12:i + 44].decode("ascii")) for i in range(0, SIZE - len(END), LINE))
    except ValueError:
        raise gf1.Gf1Error("not a recovery file, or damaged")
    if len(body) != BODY:
        raise gf1.Gf1Error("not a recovery file, or damaged")
    good = encode(body)
    if good != raw:
        line = next(i for i in range(0, SIZE, LINE) if good[i:i + LINE] != raw[i:i + LINE]) // LINE
        raise gf1.Gf1Error(f"line {line + 1} is damaged")
    return body


def stock_body(stock: bytes) -> bytes:
    if hashlib.sha256(stock).hexdigest() != gf1.STOCK_SHA256:
        raise gf1.Gf1Error("--stock is not the stock GF1 1.22 update file")
    return gf1.deframe(stock)[:BODY]


def check_dump(dump: bytes, stock: bytes) -> None:
    """Raises unless `dump` is a GF1's flash with unchanged 1.22 firmware and usable settings."""
    if len(dump) != BODY:
        raise gf1.Gf1Error(f"the dump is {len(dump):#x} bytes, not {BODY:#x}")
    h = gf1.header(dump)
    if h["model"] != MODEL or h["version"] != 0x122:
        raise gf1.Gf1Error(f"the dump is not from a GF1 on 1.22 (model {h['model']:#x}, version {h['version']:#x})")
    if other := compare(dump, stock)[1]:
        raise gf1.Gf1Error("the firmware in the dump is not Panasonic's, or the dump is bad: it differs at "
                           + _ranges(other))
    if not any(settings_valid(dump, at, stock) for at in SETTINGS):
        raise gf1.Gf1Error("neither copy of the settings in the dump is valid")


def settings_valid(body: bytes, at: int, stock: bytes) -> bool:
    index = struct.unpack_from(f"<{MARKS}H", stock, MARK_AT)
    value = struct.unpack_from(f"<{MARKS}H", stock, MARK_VALUE)
    return all(struct.unpack_from("<H", body, at + 2 * i)[0] == v for i, v in zip(index, value))


def notes(body: bytes, stock: bytes) -> list[str]:
    out = []
    if body == stock:
        out.append("holds Panasonic's file: replaces the camera's settings, its data at 0x760000 to 0x7dffff (very likely the "
                   "registered faces) and at 0x7e0000 to 0x7effff (saved with the settings, not known what)")
    if all(struct.unpack_from("<H", body, at + INITIAL)[0] != 1 for at in SETTINGS):
        out.append("its settings say INITIAL SETTINGS not done: the camera will likely need that procedure after "
                   "a recovery (service manual p. 14)")
    return out


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(prog="gf1ahx", description=__doc__.split("\n\n")[0],
                                 epilog="\n\n".join(__doc__.split("\n\n")[2:]),
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make", help="write the recovery file")
    c = sub.add_parser("check", help="check a recovery file, above all the copy on the card")
    c.add_argument("file", type=Path)
    for p in m, c:
        p.add_argument("--stock", type=Path, required=True, help="GF1__122.bin")
        p.add_argument("--dump", type=Path, help="the camera's own flash, from gf1usb read")
    m.add_argument("--out", type=Path, default=Path("out/gf1/GF1.AHX"))
    a = ap.parse_args(argv)
    target = a.out if a.cmd == "make" else a.file
    try:
        # Any name for a copy kept elsewhere, but not the one that has the adjustment data overwritten.
        if target.name.upper() == "GF1E.AHX":
            raise gf1.Gf1Error("GF1E.AHX would make the camera overwrite its adjustment data: rename it to GF1.AHX")
        stock = stock_body(a.stock.read_bytes())
        wanted = stock
        if a.dump:
            wanted = a.dump.read_bytes()
            check_dump(wanted, stock)
        if a.cmd == "check":
            body = decode(a.file.read_bytes())
            if body != wanted:
                raise gf1.Gf1Error(f"intact, but not made from {(a.dump or a.stock).name}")
            print(f"{a.file}: complete, and holds {(a.dump or a.stock).name}")
        else:
            if a.out.exists():
                raise gf1.Gf1Error(f"{a.out} exists, not overwritten")
            raw, body = encode(wanted), wanted
            if decode(raw) != wanted:
                raise gf1.Gf1Error("the file does not give the image back")
            a.out.parent.mkdir(parents=True, exist_ok=True)
            with a.out.open("xb") as f:
                f.write(raw)
            print(f"{a.out}  {len(raw)} bytes  sha256 {hashlib.sha256(raw).hexdigest()}")
        for n in notes(body, stock):
            print("note: " + n)
        if a.cmd == "make":
            print("NOT TESTED ON ANY CAMERA. After copying it to a card, run 'gf1ahx check' on the copy.")
    except (gf1.Gf1Error, OSError) as e:
        raise SystemExit(str(e))


if __name__ == "__main__":
    main()
