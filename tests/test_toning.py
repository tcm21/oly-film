"""plugin/filmlook/toning.c on the host, against the camera model's formula."""

import ctypes
import shutil
import subprocess
from pathlib import Path

import pytest

np = pytest.importorskip("numpy")

from looklab import camera, looks  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
N = 256
Table = ctypes.c_uint32 * (3 * N)
Curve = ctypes.c_uint16 * N
Pm = ctypes.c_int8 * 6
# a gamma-shaped curve, as the camera's +0xE4
GAMMA = np.round((np.arange(N) / (N - 1)) ** 0.45 * 1023).astype(int)


@pytest.fixture(scope="module")
def lib(tmp_path_factory):
    gcc = shutil.which("gcc")
    if not gcc:
        pytest.skip("no host gcc")
    so = tmp_path_factory.mktemp("toning") / "toning.so"
    subprocess.run([gcc, "-shared", "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror", "-o", str(so),
                    str(ROOT / "plugin" / "filmlook" / "toning.c")], check=True)
    so = ctypes.CDLL(str(so))
    so.toning_any.restype = ctypes.c_bool
    return so


def made(lib, pm, strength=100):
    out = Table()
    lib.toning_make(out, Curve(*GAMMA), Pm(*pm), strength)
    return np.array(out, int).reshape(3, N).T


def test_the_tables_are_the_models(lib):
    toned = [x.toning for x in looks.load(ROOT / "looks") if any(x.toning)]
    assert toned
    for pm in [*toned, (100,) * 6, (-100,) * 6, (100, -100, 0, -100, 100, 0)]:
        for strength in (100, 50, 10):
            x = np.repeat(GAMMA[:, None] / 1023, 3, 1)
            want = camera.toning(x, [v * strength / 100 for v in pm]) * 1023
            assert np.abs(made(lib, pm, strength) - want).max() <= 1.5, (pm, strength)


def test_black_and_white_stay_and_each_part_moves_its_tones(lib):
    got = made(lib, (15, -11, 0, 0, 0, 20))
    assert (got[0] == GAMMA[0]).all() and (got[-1] == GAMMA[-1]).all()
    low, high = np.searchsorted(GAMMA, 341), np.searchsorted(GAMMA, 682)
    assert got[low, 0] > GAMMA[low] > got[low, 1]
    assert got[high, 2] > GAMMA[high]
    assert got[low, 2] - GAMMA[low] < got[high, 2] - GAMMA[high]


def test_nothing_to_do(lib):
    assert not lib.toning_any(Pm(0, 0, 0, 0, 0, 0), 100)
    assert not lib.toning_any(Pm(1, 0, 0, 0, 0, 0), 0)
    assert lib.toning_any(Pm(0, 0, 0, 0, 0, -1), 10)
    assert (made(lib, (15, -11, 15, 0, 0, 0), 0) == GAMMA[:, None]).all()
