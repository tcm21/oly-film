"""The GF1 USB flash reader against a model of the camera's side, written from the firmware (FUN_4010f3f0,
FUN_400ceb0b, FUN_400cf1ae, FUN_400d00ae, FUN_4010f9ec) and corrected by what a GF1 did on Dec 23, 2026. No real camera is involved."""

import random

import pytest
from test_gf1 import needs_stock, stock

from lumixfw import patch as gf1
from lumixfw import usbread as gf1usb

PACKET = 512


class Timeout(Exception):
    pass


class Camera:
    """Drops an announcement that comes less than 5 ms after the request, and sends the frame only once the second
    read is announced too, as a real GF1 does."""

    now = 0.0  # moved on by the reader's own waits (see `clock`)

    def __init__(self, flash: bytes):
        self.flash, self.written = flash, 0.0
        self.state, self.fifo, self.frame, self.sent = 0, [], b"", 0
        self.asked: list[int] = []
        self.spoil = lambda n, frame: frame  # n counts requests from 1

    def ctrl_transfer(self, kind, req, value, index, data=None, timeout=None):
        assert (kind, req, value) == (0x40, 0, 0) and index in (0, 1) and not data and timeout
        if index == 0:
            self.state, self.fifo = 5, []
            return 0
        self.sent = 0
        if Camera.now - self.written < 0.005:
            return 0
        if self.state == 1:
            self.fifo.append(b"\x01")
            self.state = 2
        elif self.state == 2:
            self.pump()
        return 0

    def write(self, ep, data, timeout=None):
        assert ep == 0x01 and self.state == 5 and timeout
        # The safety claim: one command, one block, inside the flash, whatever the caller did.
        assert len(data) == 16 and data[0] == 8 and data[1] ^ data[2] == 0xFF and data[3] == 0x5C
        assert data[14] == sum(data[1:14]) & 0xFF and data[12] == data[13] == data[15] == 0
        start, end = int.from_bytes(data[4:8], "little"), int.from_bytes(data[8:12], "little")
        assert end - start == 0x400 and 0x40000000 <= start and end <= 0x40800000
        self.asked.append(start - 0x40000000)
        body = bytearray(b"\x01\x00\xff\x05") + self.flash[start - 0x40000000:end - 0x40000000]
        total = 0
        for b in body[1:]:
            total = total + b & 0xFF
        self.frame = self.spoil(len(self.asked), bytes(body) + bytes([total, 0]))
        self.state, self.written = 1, Camera.now
        return len(data)

    def pump(self):
        while len(self.fifo) < 2 and self.state == 2:
            part = self.frame[self.sent:self.sent + PACKET]
            self.fifo.append(part)
            self.sent += len(part)
            if self.sent >= len(self.frame):
                self.state = 7

    def read(self, ep, size, timeout=None):
        assert ep == 0x82 and size % PACKET == 0 and timeout
        out = b""
        while len(out) < size:
            if not self.fifo:
                raise Timeout("timed out")
            part = self.fifo.pop(0)
            out += part
            if self.state == 2 and part != b"\x01":
                self.pump()
            if len(part) < PACKET:
                break
        return out


@pytest.fixture(autouse=True)
def clock(monkeypatch):
    def sleep(seconds):
        Camera.now += seconds
    monkeypatch.setattr(gf1usb.time, "sleep", sleep)


@pytest.fixture
def flash(monkeypatch) -> bytes:
    """A small flash, so that whole dumps stay quick."""
    monkeypatch.setattr(gf1usb, "SIZE", 0x8000)
    return random.Random(1).randbytes(0x8000)


def reader(cam: Camera) -> gf1usb.FlashReader:
    return gf1usb.FlashReader(cam, (Timeout,))


def test_dump_gives_the_flash_back(flash):
    cam = Camera(flash)
    r = reader(cam)
    assert gf1usb.dump(r) == flash
    assert r.retries == 0
    assert set(cam.asked) == set(range(0, 0x8000, 0x400))


def test_reading_without_the_wait_gets_no_reply(flash, monkeypatch):
    monkeypatch.setattr(gf1usb, "SETTLE", 0)
    with pytest.raises(gf1usb.UsbError, match="failed 6 times, last: timed out"):
        reader(Camera(flash)).block(0)


@pytest.mark.parametrize("bad", [
    lambda f: f[:100] + bytes([f[100] ^ 1]) + f[101:],
    lambda f: f[:700],
    lambda f: b"\x08" + f[1:],
    lambda f: b"",
])
def test_a_bad_reply_is_read_again(flash, bad):
    cam = Camera(flash)
    cam.spoil = lambda n, f: bad(f) if n == 5 else f
    r = reader(cam)
    assert gf1usb.dump(r) == flash
    assert r.retries


def test_gives_up_when_every_reply_is_bad(flash):
    cam = Camera(flash)
    cam.spoil = lambda n, f: f[:50]
    with pytest.raises(gf1usb.UsbError, match="failed 6 times"):
        gf1usb.dump(reader(cam))
    assert len(cam.asked) == 6


def test_a_valid_answer_to_another_request_is_caught(flash):
    """Nothing in a reply says which block it is, so only the second pass can see this."""
    cam, last = Camera(flash), [b""]

    def late(n, f):
        last.append(f)
        return last[-2] or f
    cam.spoil = late
    with pytest.raises(gf1usb.UsbError, match="two passes differ"):
        gf1usb.dump(reader(cam))


@pytest.mark.parametrize("offset", [-0x400, 0x200, 1, 0x800000, 0x4000_0000])
def test_only_whole_flash_blocks_can_be_asked_for(offset):
    cam = Camera(b"")
    with pytest.raises(ValueError):
        reader(cam).block(offset)
    assert not cam.asked


def test_last_block_of_the_real_size():
    cam = Camera(bytes(0x7FFC00) + b"\xa5" * 0x400)
    assert reader(cam).block(0x7FFC00) == b"\xa5" * 0x400


def test_another_model_is_refused():
    with pytest.raises(gf1usb.UsbError, match="not a GF1"):
        gf1usb.identify(reader(Camera(bytes(0x1000))))


@needs_stock
def test_command_line(tmp_path, monkeypatch, capsys):
    image = bytearray(gf1.deframe(stock())[:0x800000])
    monkeypatch.setattr(gf1usb, "SIZE", 0x8000)
    cam, closed = Camera(bytes(image)), []

    def opened():
        return reader(cam), lambda: closed.append(1)
    out = tmp_path / "new" / "flash.bin"
    gf1usb.main(["info"], opened)
    gf1usb.main(["read", "--out", str(out), "--stock", str(gf1_path())], opened)
    assert out.read_bytes() == image[:0x8000]
    assert "firmware 1.22, build 0x30" in (said := capsys.readouterr().out) and "nowhere, as expected" in said
    asked = len(cam.asked)
    with pytest.raises(SystemExit, match="not overwritten"):
        gf1usb.main(["read", "--out", str(out)], opened)
    assert len(cam.asked) == asked and closed == [1, 1]


def gf1_path():
    from test_gf1 import STOCK
    return STOCK


@needs_stock
def test_compare_tells_the_cameras_own_data_apart():
    image = gf1.deframe(stock())[:0x800000]
    flash = bytearray(image)
    flash[0x7F0010] ^= 1
    flash[0x7F6DFF] ^= 1
    assert gf1usb.compare(bytes(flash), image) == ([(0x7F0000, 0x7F0200), (0x7F6C00, 0x7F6E00)], [])
    flash[0x7F6E00] ^= 1
    assert gf1usb.compare(bytes(flash), image)[1] == [(0x7F6E00, 0x7F7000)]


@needs_stock
def test_the_font_block_the_camera_erases_itself():
    image = gf1.deframe(stock())[:0x800000]
    flash = bytearray(image)
    flash[0x740000:0x750000] = b"\xff" * 0x10000
    assert gf1usb.compare(bytes(flash), image)[1]  # Panasonic's settings do not lead to the erase
    flash[0x7F02FA:0x7F02FC] = b"\x00\x01"  # as on the author's camera
    own, other = gf1usb.compare(bytes(flash), image)
    assert not other and own[0][0] == 0x740000
    flash[0x748000] = 0  # neither the font nor empty
    assert gf1usb.compare(bytes(flash), image)[1]
