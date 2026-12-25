"""The colour chart (looklab/chart.py), with the other program's edits simulated."""

import dataclasses
import json
import sys

import pytest

np = pytest.importorskip("numpy")
pytest.importorskip("scipy")
PIL = pytest.importorskip("PIL")
from PIL import Image, ImageCms, ImageFilter  # noqa: E402

from conftest import STOCK, stock_image  # noqa: E402

from looklab import __main__, camera, chart, cube, export, looks  # noqa: E402


def developed(edit=lambda x: x, after=lambda a: a, **save):
    """A function writing the chart as an editor would export it."""
    def write(path):
        a = after(np.clip(edit(chart.image() / 255), 0, 1) * 255)
        Image.fromarray(np.rint(np.clip(a, 0, 255)).astype(np.uint8)).save(path, **save)
        return path
    return write


def test_the_chart_holds_every_point_once():
    points = list(chart._points())
    assert len(set(points)) == chart.SIZE**3
    assert all(sum(abs(p - q) for p, q in zip(a, b)) == 1 for a, b in zip(points, points[1:]))
    slots, refs = chart._layout()
    used = slots + [s for places in refs for s in places]
    assert len(set(used)) == len(used) == chart.SIZE**3 + 9 * len(chart.REFERENCES)
    assert 255 % (chart.SIZE - 1) == 0


def test_the_unedited_chart_reads_back_as_no_change(tmp_path):
    chart.write(tmp_path / chart.NAME)
    got, warnings = chart.read(tmp_path / chart.NAME)
    np.testing.assert_allclose(got.table, cube.grid(chart.SIZE), atol=1.01 / 255)  # JPEG rounds a level
    assert warnings == []


def test_an_edit_reads_back_through_jpeg_and_sharpening(tmp_path):
    def edit(x):
        return np.clip(x[..., [1, 2, 0]] ** 1.2, 0, 1)

    path = developed(edit, quality=90)(tmp_path / "e.jpg")
    with Image.open(path) as im:
        im.filter(ImageFilter.UnsharpMask(2, 80, 0)).save(path, quality=90)
    got, _ = chart.read(path)
    assert np.abs(got.table - edit(cube.grid(chart.SIZE))).mean() < 1.5 / 255


def test_an_edit_that_depends_on_the_place_is_refused(tmp_path):
    y, x = np.mgrid[:chart.HEIGHT, :chart.WIDTH]
    far = ((x / chart.WIDTH - 0.5) ** 2 + (y / chart.HEIGHT - 0.5) ** 2)[..., None]
    path = developed(after=lambda a: a * (1 - 0.4 * far), format="PNG")(tmp_path / "v.png")
    with pytest.raises(chart.ChartError, match="where a pixel is"):
        chart.read(path)


def test_grain_is_warned_of(tmp_path):
    noise = np.random.default_rng(1).normal(0, 6, (chart.HEIGHT, chart.WIDTH, 1))
    got, warnings = chart.read(developed(after=lambda a: a + noise, format="PNG")(tmp_path / "g.png"))
    assert len(warnings) == 1 and "grain" in warnings[0]


def test_other_pictures_are_refused(tmp_path):
    chart.write(tmp_path / chart.NAME)
    with Image.open(tmp_path / chart.NAME) as im:
        im.resize((chart.WIDTH // 2, chart.HEIGHT // 2)).save(tmp_path / "small.png")
        im.transpose(Image.Transpose.ROTATE_90).save(tmp_path / "turned.png")
        im.transpose(Image.Transpose.ROTATE_180).save(tmp_path / "over.png")
        lab = ImageCms.ImageCmsProfile(ImageCms.createProfile("LAB"))
        im.save(tmp_path / "other.png", icc_profile=lab.tobytes())
    for name, why in (("small", "full size"), ("turned", "full size"), ("over", None), ("other", "as sRGB")):
        with pytest.raises(chart.ChartError, match=why):
            chart.read(tmp_path / f"{name}.png")


@pytest.mark.slow
def test_an_exported_chart_fits_to_the_look_it_was_given(tmp_path, monkeypatch, capsys):
    stock_image()
    model = camera.Camera.from_stock(STOCK.read_bytes())
    gold = dataclasses.replace({x.id: x for x in looks.load()}["Gold200"], warmth=(0, 0))  # only the matrix is compared
    wanted = export.cube(model, gold)
    path = developed(wanted.apply, format="JPEG", quality=100)(tmp_path / "gold.jpg")

    def run(*args):
        monkeypatch.setattr(sys, "argv", ["looklab", *args])
        __main__.main()

    run("chart", "--out", str(tmp_path / "c"))
    assert (tmp_path / "c" / chart.NAME).is_file()
    run("fit", str(path), "--id", "Back", "--stock", str(STOCK), "--out", str(tmp_path / "fit"))
    assert "contrast +0, saturation +0" in capsys.readouterr().out
    data = json.loads((tmp_path / "fit" / "Back.json").read_text())
    np.testing.assert_allclose(np.ravel(data["matrix"]), gold.matrix, atol=120)
