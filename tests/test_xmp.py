"""Lightroom profiles (looklab/xmp.py)."""

import struct
import sys
import zlib

import pytest

np = pytest.importorskip("numpy")
pytest.importorskip("scipy")

from conftest import STOCK, stock_image  # noqa: E402

from looklab import __main__, camera, cube, export, looks, xmp  # noqa: E402

LOOKS = {x.id: x for x in looks.load()}
# every channel out of another one: reversed or swapped axes show
TURNED = cube.grid(9)[..., [1, 2, 0]]


def test_the_text_encoding():
    for data in (b"", b"a", b"ab", b"abc", b"abcd", bytes(range(256)) * 3 + b"xy"):
        assert xmp.decode85(xmp.encode85(data)) == data
    assert len(xmp.ALPHABET) == len(set(xmp.ALPHABET)) == 85 and not set('&<>"') & set(xmp.ALPHABET)
    assert xmp.encode85((86).to_bytes(4, "little")) == "11000"  # lowest digit first
    for bad in ("0", "00000 0", '00"00', "#####"):
        with pytest.raises(xmp.XmpError):
            xmp.decode85(bad)


def test_the_table_is_stored_as_differences_red_slowest():
    data = xmp.block(cube.grid(5))
    assert struct.unpack_from("<4I", data) == (1, 1, 3, 5)
    assert not any(data[16:16 + 6 * 5**3])  # no change is all zeros
    assert struct.unpack_from("<3I2d", data, 16 + 6 * 5**3) == (0, 1, 0, 0.0, 2.0)
    table = cube.grid(5)
    table[0, 0, 1] = [1.0, 0.0, 0.25]  # blue one step: the second entry
    assert struct.unpack_from("<3H", xmp.block(table), 22) == (0xFFFF, 0, 0)


def test_a_profile_reads_back(tmp_path):
    text = xmp.profile(TURNED, 'Turned <"&">')
    (tmp_path / "t.xmp").write_text(text, encoding="utf-8")
    got, left = xmp.read(tmp_path / "t.xmp")
    assert (got.title, left) == ('Turned <"&">', [])
    np.testing.assert_allclose(got.table, TURNED, atol=1 / 0xFFFF)
    np.testing.assert_allclose(got.apply([1.0, 0.0, 0.0]), [0.0, 0.0, 1.0], atol=1e-4)
    assert xmp.profile(TURNED, 'Turned <"&">') == text  # the same look, the same file
    other = xmp.profile(cube.grid(9), 'Turned <"&">')
    uuid = lambda t: t.split('crs:UUID="')[1][:32]
    assert uuid(other) == uuid(text) and other != text


def test_a_base_profile_is_named_only_when_asked_for():
    assert "CameraProfile" not in xmp.profile(TURNED, "T")
    assert 'crs:CameraProfile="Camera Natural"' in xmp.profile(TURNED, "T", base="Camera Natural")


def test_sliders_beside_the_table_are_named(tmp_path):
    text = xmp.profile(TURNED, "T").replace('crs:HasSettings="True"', 'crs:Contrast2012="+20" crs:Exposure2012="0.00"')
    (tmp_path / "t.xmp").write_text(text, encoding="utf-8")
    assert xmp.read(tmp_path / "t.xmp")[1] == ["it also sets Contrast2012, which are not read"]


@pytest.mark.parametrize("text", ["not xml", "<a/>",
                                  xmp.profile(TURNED, "T").replace('crs:Table_', 'crs:Other_')])
def test_a_file_without_a_table_is_refused(tmp_path, text):
    (tmp_path / "t.xmp").write_text(text, encoding="utf-8")
    with pytest.raises(xmp.XmpError):
        xmp.read(tmp_path / "t.xmp")


def test_damaged_data_is_refused():
    good = xmp.block(TURNED)
    for raw in (struct.pack("<I", len(good) + 1) + zlib.compress(good), b"\x10\0\0\0nonsense", b"\x10"):
        with pytest.raises(xmp.XmpError):
            xmp.unpack(xmp.encode85(raw))
    with pytest.raises(xmp.XmpError):
        xmp.unblock(good[:200])


# the 8-bit values of sRGB's red in the other spaces, as colour converters give them
@pytest.mark.parametrize("space, red", [((1, 3), (219, 0, 0)), ((2, 2), (179, 70, 26))])
def test_tables_in_other_colour_spaces(space, red):
    n = 17
    same = xmp.to_srgb(cube.grid(n), *space)
    np.testing.assert_allclose(same.apply(cube.grid(5)), cube.grid(5), atol=0.02)
    constant = np.broadcast_to(np.array(red) / 255, (n, n, n, 3))
    np.testing.assert_allclose(xmp.to_srgb(constant, *space).apply([0.5, 0.5, 0.5]), [1, 0, 0], atol=0.02)


def test_an_unknown_colour_space_is_refused():
    with pytest.raises(xmp.XmpError):
        xmp.to_srgb(TURNED, 9, 1)


@pytest.mark.slow
def test_the_command_writes_profiles_that_fit_back(tmp_path, monkeypatch, capsys):
    stock_image()
    model = camera.Camera.from_stock(STOCK.read_bytes())

    def run(*args):
        monkeypatch.setattr(sys, "argv", ["looklab", *args, "--stock", str(STOCK)])
        __main__.main()

    run("xmp", "Off", "Gold200", "--out", str(tmp_path))
    got, _ = xmp.read(tmp_path / "E-P2 Gold200.xmp")
    assert got.title == "E-P2 Kodak Gold"
    np.testing.assert_allclose(got.table, export.cube(model, LOOKS["Gold200"], 32).table, atol=1e-4)
    np.testing.assert_allclose(xmp.read(tmp_path / "E-P2 Off.xmp")[0].table, cube.grid(32), atol=1e-4)
    run("fit", str(tmp_path / "E-P2 Gold200.xmp"), "--id", "Back", "--out", str(tmp_path / "fit"))
    assert "contrast +0, saturation +0" in capsys.readouterr().out
    assert (tmp_path / "fit" / "Back.json").is_file()
