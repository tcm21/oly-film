""".cube files (looklab/cube.py) and the looks exported to them (export.py)."""

import dataclasses

import pytest

np = pytest.importorskip("numpy")
pytest.importorskip("PIL")

from conftest import stock_image  # noqa: E402
from test_camera import FAKE, LOOKS, PHOTOS  # noqa: E402

from looklab import camera, cube, export, looks, photos  # noqa: E402


def swap_red_blue(size):
    return cube.Cube(cube.grid(size)[..., ::-1], "swap")


def test_red_changes_fastest_in_the_file(tmp_path):
    cube.write(tmp_path / "a.cube", swap_red_blue(3), ["a comment"])
    lines = (tmp_path / "a.cube").read_text().splitlines()
    assert lines[:3] == ['TITLE "swap"', "# a comment", "LUT_3D_SIZE 3"]
    data = lines[3:]
    assert data[1] == "0.000000 0.000000 0.500000"  # input red 0.5
    assert data[3] == "0.000000 0.500000 0.000000"  # input green 0.5
    assert data[9] == "0.500000 0.000000 0.000000"  # input blue 0.5


def test_write_then_read(tmp_path):
    table = np.random.default_rng(2).uniform(0, 1, (5, 5, 5, 3))
    cube.write(tmp_path / "a.cube", cube.Cube(table, "A look", (0, 0, 0), (2, 2, 2)))
    got = cube.read(tmp_path / "a.cube")
    assert (got.title, got.size, got.domain_min, got.domain_max) == ("A look", 5, (0, 0, 0), (2, 2, 2))
    assert got.table == pytest.approx(table, abs=1e-6)


def test_apply_is_exact_for_a_linear_table():
    rgb = np.random.default_rng(3).uniform(0, 1, (100, 3))
    assert swap_red_blue(5).apply(rgb) == pytest.approx(rgb[:, ::-1])
    assert swap_red_blue(5).apply([1.0, 1.0, 1.0]) == pytest.approx([1, 1, 1])


def test_apply_uses_the_domain(tmp_path):
    rows = "\n".join(f"{r} {g} {b}" for b in (0, 1) for g in (0, 1) for r in (0, 1))
    (tmp_path / "a.cube").write_text(f"LUT_3D_SIZE 2\nLUT_3D_INPUT_RANGE 0 4\n{rows}\n")
    assert cube.read(tmp_path / "a.cube").apply([1.0, 2.0, 4.0]) == pytest.approx([0.25, 0.5, 1.0])


TWO = "LUT_3D_SIZE 2\n" + "0 0 0\n" * 8


@pytest.mark.parametrize("text, message", [
    ("0 0 0\n", "no LUT_3D_SIZE"),
    (TWO + "0 0 0\n", "9 table lines"),
    (TWO.replace("0 0 0\n", "0 0\n", 1), "not 3 numbers"),
    (TWO.replace("0 0 0\n", "0 nan 0\n", 1), "not 3 numbers"),
    (TWO + "DOMAIN_MAX 1 1 1\n", "after the table"),
    ("LUT_1D_SIZE 2\n0 0 0\n1 1 1\n", "LUT_1D_SIZE is not supported"),
    ("DOMAIN_MAX 0 1 1\n" + TWO, "not above"),
    ("LUT_3D_SIZE 1000\n", "not 2..256"),
])
def test_bad_cube_is_refused(tmp_path, text, message):
    (tmp_path / "a.cube").write_text(text)
    with pytest.raises(cube.CubeError, match=message):
        cube.read(tmp_path / "a.cube")


def test_no_look_exports_as_the_identity():
    assert export.cube(FAKE, LOOKS["Off"], 17).table == pytest.approx(cube.grid(17), abs=1e-12)


@pytest.mark.parametrize("ident", ["TriX", "HP5", "AcrosR", "Ortho"])
def test_black_and_white_cubes_are_grey(ident):
    """With the camera's own curves: the synthetic ones do not clip, so they show no tint."""
    table = export.cube(camera.Camera.from_stock(stock_image()), LOOKS[ident], 17).table
    assert np.ptp(table, axis=-1).max() < 1e-9


def test_notes_say_what_a_cube_leaves_out():
    assert len(export.notes(LOOKS["Gold200"])) == 3  # the two general lines and the WB shift
    more = dataclasses.replace(LOOKS["Gold200"], picture={"saturation": 3})
    assert "saturation +3 is not modelled" in " ".join(export.notes(more))
    assert "saturation" not in " ".join(export.notes(LOOKS["Aerochrome"]))
    assert "fitted colour maps" in " ".join(export.notes(LOOKS["RoseMatte"]))


def test_the_cube_has_the_looks_highlight_and_shadow():
    cine = {x.id: x for x in looks.load()}["Cinestill"]
    assert cine.curve and not any("tone curve" in n for n in export.notes(cine))
    got = export.cube(FAKE, cine, 17).table
    plain = export.cube(FAKE, dataclasses.replace(cine, curve={}), 17).table
    assert got[12, 12, 12].mean() < plain[12, 12, 12].mean()  # Highlight -3.5: a lighter grey comes down


@pytest.mark.slow
def test_exported_cubes_match_the_camera(tmp_path):
    """The photos of Dec 15 through the written .cube files (see test_camera.py)."""
    if not PHOTOS.is_dir():
        pytest.skip(f"no photos at {PHOTOS} (set EP2_PHOTOS)")
    model = camera.Camera.from_stock(stock_image())
    for ident in ("Gold200", "Cinestill", "Portra400", "TriX"):
        cube.write(tmp_path / f"{ident}.cube", export.cube(model, LOOKS[ident]))
    got = photos.compare(model, PHOTOS, list(LOOKS.values()),
                         lambda rgb, look, stock, shot: cube.read(tmp_path / f"{look.id}.cube").apply(rgb))
    assert len(got) == 4
    for ident, r in got.items():
        assert r["mean"] < 0.35 and r["mean"] < 0.7 * r["untouched"], (ident, r)


def test_the_cube_has_the_looks_warmth():
    """Warmth tints greys, so the cube of a warm look is warmer than the same look with none."""
    gold = {x.id: x for x in looks.load()}["Gold200"]
    assert any(gold.warmth) and not any("warmth" in n for n in export.notes(gold))
    warm = export.cube(FAKE, gold, 17).table
    plain = export.cube(FAKE, dataclasses.replace(gold, warmth=(0, 0)), 17).table
    mid = (8, 8, 8)
    assert warm[mid][0] > plain[mid][0] and warm[mid][2] < plain[mid][2]
