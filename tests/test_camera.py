"""The camera model (looklab/camera.py, photos.py)."""

import dataclasses
import os
from pathlib import Path

import pytest

np = pytest.importorskip("numpy")
pytest.importorskip("PIL")

from conftest import ROOT, stock_image  # noqa: E402

from looklab import camera, looks, photos  # noqa: E402

# the matrix model: the photos of Dec 15 were shot before the plugin had warmth or Highlight and Shadow,
# and a fit finds neither, so these looks have none (the real ones: looks.load())
LOOKS = {x.id: dataclasses.replace(x, warmth=(0, 0), curve={}) for x in looks.load()}
PHOTOS = Path(os.environ.get("EP2_PHOTOS") or ROOT.parent / "flashtest" / "ep2" / "cameramodel")
# a later set, not used to build the model (except to confirm contrast -2 and +1)
PHOTOS2 = ROOT.parent / "flashtest" / "ep2" / "cameramodel2"
# Aerochrome's matrix is far from the others' and the model is worse there
LIMIT = {"Aerochrome": 0.45}
# the stock matrix and what the camera recorded with each look on (maker notes, Dec 15)
RECORDED = {
    "Gold200": (128, 44, -44, -6, 143, -9, -44, -40, 212),
    "Cinestill": (186, -42, -16, -16, 163, -19, -7, 8, 127),
    "Portra400": (139, 40, -51, -5, 144, -11, -32, 6, 154),
    "TriX": (51, 78, -1, 51, 78, -1, 51, 78, -1),
}
# synthetic curves: a gamma for G, straight lines for contrast, so no firmware data is needed
RAMP = np.linspace(0, 1, 256)
FAKE = camera.Camera([RAMP ** (1 / 2.2) if i == camera.GAMMA else RAMP for i in range(camera.CURVE_N)])
COLOURS = np.random.default_rng(1).uniform(0.3, 0.6, (200, 3))


@pytest.mark.parametrize("ident", RECORDED)
def test_compose_gives_what_the_camera_recorded(ident):
    assert tuple(camera.compose(LOOKS[ident].matrix, camera.CAM)) == RECORDED[ident]


def test_no_look_returns_the_stock_jpeg():
    assert FAKE.look(COLOURS, LOOKS["Off"]) == pytest.approx(COLOURS, abs=1e-3)


def test_a_look_leaves_greys_and_a_mono_look_makes_them():
    grey = np.repeat(np.linspace(0.1, 0.9, 9)[:, None], 3, 1)
    plain = dataclasses.replace(LOOKS["Gold200"], warmth=(0, 0))  # warmth tints greys, a matrix does not
    assert FAKE.look(grey, plain) == pytest.approx(grey, abs=1e-3)
    mono = FAKE.look(COLOURS, LOOKS["AcrosR"])
    assert np.ptp(mono, axis=1) == pytest.approx(0, abs=1e-9)


def test_warmth_tints_greys_and_a_look_with_none_is_unchanged():
    grey = np.repeat(np.linspace(0.2, 0.8, 7)[:, None], 3, 1)
    warm = FAKE.look(grey, dataclasses.replace(LOOKS["Off"], warmth=(40, -60)))
    assert np.all(warm[:, 0] > grey[:, 0]) and np.all(warm[:, 2] < grey[:, 2])
    assert warm[:, 1] == pytest.approx(grey[:, 1], abs=5e-3)
    # no change to the gains, no change to the answer
    assert camera.change_of(LOOKS["Gold200"].matrix, camera.CAM) == pytest.approx(
        np.reshape(camera.compose(LOOKS["Gold200"].matrix, camera.CAM), (3, 3)) @ np.linalg.inv(np.reshape(camera.CAM, (3, 3))))


def shot(name, time, matrix, saturation=0):
    return photos.Shot(Path(name), time, matrix, 0, saturation)


def test_saturation_scales_the_colour():
    grey = np.full_like(COLOURS, 0.5) + (COLOURS - 0.45) * 0.2  # well inside sRGB
    more = dataclasses.replace(LOOKS["Off"], picture={"saturation": 1})
    a, b = camera.ycc(FAKE.look(grey, LOOKS["Off"])), camera.ycc(FAKE.look(grey, more))
    assert b[0] == pytest.approx(a[0], abs=1e-9)
    assert b[1] == pytest.approx(a[1] * camera.SATURATION[1], abs=1e-3)
    assert b[2] == pytest.approx(a[2] * camera.SATURATION[1], abs=1e-3)


def test_a_second_stock_shot_with_other_settings_is_the_look_off():
    shots = [shot("a.jpg", "1", camera.CAM, saturation=1), shot("b.jpg", "1", camera.CAM)]
    [(stock, [(look, other)])] = photos.group(shots, list(LOOKS.values()))
    assert (stock.path.name, look.id, other.path.name) == ("b.jpg", "Off", "a.jpg")


def test_photos_are_grouped_by_time_and_matrix():
    shots = [shot("a.jpg", "1", RECORDED["Gold200"]), shot("b.jpg", "1", camera.CAM),
             shot("c.jpg", "1", RECORDED["TriX"])]
    [(stock, others)] = photos.group(shots, list(LOOKS.values()))
    assert stock.path.name == "b.jpg"
    assert [(x.id, s.path.name) for x, s in others] == [("Gold200", "a.jpg"), ("TriX", "c.jpg")]


def test_photos_without_their_stock_shot_are_refused():
    shots = [shot("a.jpg", "1", RECORDED["Gold200"]), shot("c.jpg", "1", RECORDED["TriX"])]
    with pytest.raises(photos.PhotoError, match="a.jpg, c.jpg"):
        photos.group(shots, list(LOOKS.values()))


@pytest.mark.slow
@pytest.mark.parametrize("folder", [PHOTOS, PHOTOS2], ids=["first", "second"])
def test_model_matches_the_camera(folder):
    """The photos of Dec 15: $EP2_PHOTOS or flashtest/ep2/cameramodel, and flashtest/ep2/cameramodel2,
    beside the repository."""
    if not folder.is_dir():
        pytest.skip(f"no photos at {folder}")
    got = photos.compare(camera.Camera.from_stock(stock_image()), folder, list(LOOKS.values()))
    assert got
    for ident, r in got.items():
        assert r["mean"] < LIMIT.get(ident, 0.35) and r["mean"] < 0.7 * r["untouched"], (ident, r)
