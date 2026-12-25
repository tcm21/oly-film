"""Fitting a look to a .cube (looklab/fit.py)."""

import json
import sys

import pytest

np = pytest.importorskip("numpy")
pytest.importorskip("PIL")
pytest.importorskip("scipy")

from conftest import STOCK, stock_image  # noqa: E402
from test_camera import LOOKS, RAMP  # noqa: E402

from looklab import __main__, camera, card, cube, export, fit, looks  # noqa: E402

BOUND = fit.bound_of(list(LOOKS.values()))
# synthetic curves: a gamma for G and a different S or reverse S for each contrast step
STEPS = {n: step for step, n in camera.CONTRAST.items()}


def _curve(i: int):
    if i == camera.GAMMA:
        return RAMP ** (1 / 2.2)
    return RAMP - 0.04 * STEPS.get(i, 0) * np.sin(2 * np.pi * RAMP)


FAKE = camera.Camera([_curve(i) for i in range(camera.CURVE_N)])
MATRIX = (3700, 600, -204, 150, 3800, 146, -300, 500, 3896)


@pytest.mark.slow
def test_a_look_comes_back_from_its_own_cube():
    look = fit.look_of(MATRIX, 1, 0)
    got = fit.fit(FAKE, export.cube(FAKE, look), BOUND)
    assert (got.contrast, got.saturation) == (1, 0)
    assert got.mean < 0.05 and got.grey_max < 0.05
    assert np.abs(np.subtract(camera.compose(got.matrix, camera.CAM),
                              camera.compose(MATRIX, camera.CAM))).max() <= 1


@pytest.mark.slow
def test_a_warmed_grey_is_fitted_with_warmth():
    # a matrix alone leaves greys as they are (its rows sum to 1): the warmth takes the cast
    warm = cube.Cube(np.clip(cube.grid(17) + [0.04, 0.0, -0.04], 0, 1))
    got = fit.fit(FAKE, warm, BOUND)
    assert got.warmth[0] > 0 > got.warmth[1]
    assert got.grey_mean < 1.0 and got.mean < 0.5  # a matrix alone: grey 1.2 and up
    for r in range(3):
        assert sum(got.matrix[3 * r:3 * r + 3]) == 4096


@pytest.mark.slow
def test_a_warmth_comes_back_from_its_own_cube():
    look = fit.look_of(MATRIX, 0, 0, warmth=(40, -30))
    got = fit.fit(FAKE, export.cube(FAKE, look), BOUND)
    assert got.mean < 0.05 and got.grey_max < 0.05
    assert max(abs(a - b) for a, b in zip(got.warmth, (40, -30))) <= 5


@pytest.mark.slow
def test_a_curve_comes_back_from_its_own_cube():
    look = fit.look_of(MATRIX, 0, 0, curve={"highlight": 1.5, "shadow": -2.0})
    got = fit.fit(FAKE, export.cube(FAKE, look), BOUND)
    assert got.mean < 0.05
    assert abs(got.curve.get("highlight", 0) - 1.5) <= 0.1 and abs(got.curve.get("shadow", 0) + 2.0) <= 0.1


@pytest.mark.slow
def test_toning_comes_back_from_its_own_cube():
    toning = (30, -20, 10, -40, 25, 15)
    look = fit.look_of(MATRIX, 0, 0, toning=toning)
    got = fit.fit(FAKE, export.cube(FAKE, look), BOUND)
    assert got.mean < 0.05
    assert max(abs(a - b) for a, b in zip(got.toning, toning)) <= 5


@pytest.mark.slow
def test_a_fit_with_warmth_curve_and_toning_is_a_look_the_card_takes():
    flashed = looks.load()
    look = fit.look_of(MATRIX, 1, 0, warmth=(40, -30), curve={"highlight": 1.5, "shadow": -2.0},
                       toning=(30, -20, 10, -40, 25, 15))
    got = fit.fit(FAKE, export.cube(FAKE, look), BOUND)
    entry = fit.look_of(got.matrix, got.contrast, got.saturation, ident="fit", warmth=got.warmth,
                        curve=got.curve, toning=got.toning)
    card.check_range(flashed, [("Gold200", entry)], camera.CAM)
    back = card.read(flashed, card.generate(flashed, [("Gold200", entry)]))
    kept = next(x for x in back if x.id == "fit")
    assert (kept.matrix, kept.warmth, kept.curve, kept.toning) == (entry.matrix, entry.warmth, entry.curve,
                                                                  entry.toning)


@pytest.mark.slow
def test_the_matrix_stays_within_what_the_camera_has_taken():
    wild = np.array([[2.5, -1.5, 0.0], [0.0, 1.0, 0.0], [-1.5, 0.0, 2.5]])
    table = FAKE.render(FAKE.linear(cube.grid(17)) @ wild.T)
    got = fit.fit(FAKE, cube.Cube(table), BOUND)
    assert max(map(abs, camera.compose(got.matrix, camera.CAM))) <= BOUND < fit.FL_LIMIT


@pytest.mark.slow
def test_a_black_and_white_cube_gets_one_row_three_times():
    look = fit.look_of((1475, 2211, 410) * 3, 0, 0)
    got = fit.fit(FAKE, export.cube(FAKE, look), BOUND)
    assert got.matrix[:3] == got.matrix[3:6] == got.matrix[6:]
    assert got.mean < 0.05


def test_names_from_a_title():
    assert fit.names("E-P2 Portra 400") == ("Portra 400", "PORT", "PORTRA")
    assert fit.names("Ektar+ (mine)_2")[0] == "Ektar mine2"
    assert fit.names('A "very" long film look name') == ("A very long fi", "AVER", "A VERY")


def test_warnings_for_a_cube_that_is_not_made_for_these_jpegs():
    assert not fit.warnings(cube.Cube(cube.grid(5)))
    assert "mid-grey" in fit.warnings(cube.Cube(cube.grid(5) ** 2.2))[0]
    assert "domain" in fit.warnings(cube.Cube(cube.grid(5), "", (0, 0, 0), (4, 4, 4)))[0]


@pytest.fixture(scope="module")
def stock_camera():
    return camera.Camera.from_stock(stock_image())


@pytest.mark.slow
@pytest.mark.parametrize("look", looks.load(), ids=lambda look: look.id)
def test_every_look_comes_back_from_its_exported_cube(stock_camera, look):
    # with its warmth, Highlight and Shadow and toning, as the editor and the card hold them
    got = fit.fit(stock_camera, export.cube(stock_camera, look), BOUND)
    assert (got.contrast, got.saturation) == (look.picture.get("contrast", 0),
                                              look.picture.get("saturation", 0))
    assert got.mean < 0.05


@pytest.mark.slow
def test_the_command_writes_a_look_file_and_its_cube(tmp_path, monkeypatch, stock_camera):
    table = export.cube(stock_camera, LOOKS["Gold200"]).table  # no title: the file names it
    cube.write(tmp_path / "My Film.cube", cube.Cube(table))
    monkeypatch.setattr(sys, "argv", ["looklab", "fit", str(tmp_path / "My Film.cube"),
                                      "--stock", str(STOCK), "--out", str(tmp_path / "out")])
    __main__.main()
    data = json.loads((tmp_path / "out" / "MyFilm.json").read_text())
    look = looks.parse("MyFilm", data)
    assert (look.label, look.tag, look.menu) == ("My Film", "MYFI", "MY FILM")
    assert look.picture == {"contrast": 0, "saturation": 0}
    assert cube.read(tmp_path / "out" / "MyFilm.cube").size == 33


@pytest.mark.parametrize("matrix, saturation", [(MATRIX, 1), ((1475, 2211, 410) * 3, 0)], ids=["colour", "mono"])
def test_the_slopes_are_those_of_the_model(matrix, saturation, monkeypatch):
    """The fit's derivatives (camera.render_slopes) against differences, with every parameter off zero and a matrix past the bound."""
    seen = {}

    def stop(residuals, start, jac, **_):
        seen.update(f=residuals, jac=jac, n=len(start))
        raise fit.FitError("enough")
    monkeypatch.setattr(fit, "least_squares", stop)
    monkeypatch.setattr(fit, "CONTRAST", {1: camera.CONTRAST[1]})
    monkeypatch.setattr(fit, "SATURATION", {saturation: camera.SATURATION[saturation]})
    with pytest.raises(fit.FitError, match="enough"):
        fit.fit(FAKE, export.cube(FAKE, fit.look_of(matrix, 1, 0)), 50)
    free = [0.4, 0.5] if saturation == 0 else [0.15, -0.05, 0.04, 0.036, -0.07, 0.12]
    p = np.array([*free, 0.04, -0.03, 1.5, -2.0, 0.03, -0.02, 0.01, -0.04, 0.025, 0.015])
    assert len(p) == seen["n"]
    step = 1e-7
    wanted = np.stack([(seen["f"](p + step * e) - seen["f"](p - step * e)) / (2 * step) for e in np.eye(len(p))], 1)
    got = seen["jac"](p)
    assert np.abs(got[-9:]).max() > 1  # the bound is passed, so its rows count too
    # a point within a step of a corner of a curve, or of the clipping, has no one slope: a few at most
    off = np.abs(got - wanted) > 1e-4 * np.abs(wanted).max(0)
    assert got.shape == wanted.shape and off.mean() < 1e-3
