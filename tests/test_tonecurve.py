"""plugin/filmlook/tonecurve.c on the host, against the camera model's formula."""

import ctypes
import shutil
import subprocess
from pathlib import Path

import pytest

np = pytest.importorskip("numpy")

from looklab import camera, looks  # noqa: E402

SRC = Path(__file__).resolve().parents[1] / "plugin" / "filmlook"
N, SLOTS = 256, 4
Curve = ctypes.c_uint16 * N


class Slots(ctypes.Structure):
    _fields_ = [("curve", Curve * SLOTS), ("used", ctypes.c_uint32 * SLOTS), ("clock", ctypes.c_uint32)]


@pytest.fixture(scope="module")
def lib(tmp_path_factory):
    gcc = shutil.which("gcc")
    if not gcc:
        pytest.skip("no host gcc")
    so = tmp_path_factory.mktemp("tonecurve") / "tonecurve.so"
    subprocess.run([gcc, "-shared", "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror", "-o", str(so),
                    str(SRC / "tonecurve.c")], check=True)
    so = ctypes.CDLL(str(so))
    so.tonecurve_slot.restype = ctypes.c_void_p
    return so


# a straight line, and an S with flat ends as a hard stock curve has them
STOCKS = [np.round(np.linspace(0, 1023, N)).astype(int),
          np.round(np.clip((np.linspace(0, 1, N) - 0.1) / 0.8, 0, 1) ** 0.8 * 1023).astype(int)]


def made(lib, stock, h10, s10):
    out = Curve()
    lib.tonecurve_make(out, Curve(*stock), h10, s10)
    return np.array(out)


@pytest.mark.parametrize("h10,s10", [(-35, 5), (25, 30), (-10, 0), (40, 40), (-40, -40), (0, 0), (40, -40)])
def test_the_curve_is_the_models(lib, h10, s10):
    for stock in STOCKS:
        got = made(lib, stock, h10, s10)
        want = camera.highlight_shadow(stock / 1023, {"highlight": h10 / 10, "shadow": s10 / 10}) * 1023
        assert np.abs(got - np.maximum.accumulate(want)).max() <= 1
        assert (np.diff(got) >= 0).all()
        assert (got[0], got[-1]) == (stock[0], stock[-1])


def test_the_looks_directions(lib):
    line = STOCKS[0]
    assert made(lib, line, 20, 0)[192] > line[192]
    assert made(lib, line, -20, 0)[192] < line[192]
    assert made(lib, line, 0, 20)[64] < line[64]
    assert made(lib, line, 0, -20)[64] > line[64]


def test_the_flashed_curves_stay_in_range():
    root = Path(__file__).resolve().parents[1]
    for look in looks.load(root / "looks"):
        assert all(-4 <= v <= 4 for v in look.curve.values()), look.id


def slot(lib, slots, value, loaded=None):
    at = lib.tonecurve_slot(ctypes.byref(slots), Curve(*[value] * N), ctypes.c_void_p(loaded))
    assert list(Curve.from_address(at)) == [value] * N
    return at


def test_the_same_curve_keeps_its_address_and_another_gets_a_new_one(lib):
    slots = Slots()
    first = slot(lib, slots, 1)
    assert slot(lib, slots, 1, first) == first
    second = slot(lib, slots, 2, first)
    assert second != first
    assert slot(lib, slots, 1, second) == first


def test_the_curve_the_hardware_has_is_not_written_over(lib):
    slots = Slots()
    loaded = slot(lib, slots, 1)
    for value in range(2, 40):
        assert slot(lib, slots, value, loaded) != loaded
    assert list(Curve.from_address(loaded)) == [1] * N
