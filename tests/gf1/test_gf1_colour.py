"""A look's colour as GF1 colour tables (looklab/gf1colour.py). The model's numbers come from photos (docs/notes/gf1/README.md, test 2)."""

from functools import cache

import pytest
from conftest import stock_image
from test_gf1 import needs_stock, stock

pytest.importorskip("numpy")
import numpy as np

from looklab import camera, gf1, gf1colour, looks
from lumixfw import patch as patcher

LOOKS = {x.id: x for x in looks.load()}
OFF = (40, 40, 84, 84, 64, 64, 64, 64) + (0,) * 24  # what the firmware uses to switch a film mode's colour off


@cache
def image() -> bytes:
    return gf1.body(stock())


@cache
def e_p2() -> camera.Camera:
    return camera.Camera.from_stock(stock_image())


@cache
def made(look: str, mode: str, base: str = "standard"):
    curves = gf1.make(image(), gf1.tone(e_p2(), LOOKS[look]), mode, base)
    return gf1colour.make(image(), e_p2(), LOOKS[look], curves, mode, base)


def test_colour_off_is_the_usual_ycbcr():
    rgb = np.random.default_rng(1).uniform(0, 1, (500, 3))
    assert np.max(np.abs(gf1colour.picture(rgb, OFF) - np.stack(camera.ycc(rgb), -1))) < 0.005  # the tables' rounding: 0.0046 at most


def test_a_grey_stays_grey():
    grey = np.linspace(0, 1, 50)[:, None].repeat(3, 1)
    tables = (-64, 48, 52, 80, 68, 76, 64, 88) + (40,) * 12 + (-48,) * 12
    assert np.allclose(gf1colour.picture(grey, tables)[:, 1:], 0)


def test_hue_numbers():
    """Red is near number 3; a positive hue value turns towards smaller angles, a saturation value makes stronger."""
    red = np.array([[0.7, 0.3, 0.3]])
    cb, cr = gf1colour.chroma(red, OFF)
    for k in range(12):
        v = list(OFF)
        v[8 + k] = 40
        assert (np.hypot(*gf1colour.chroma(red, v))[0] > np.hypot(cb, cr)[0] * 1.001) == (k in (2, 3))
    turned = list(OFF)
    turned[20 + 3] = 40
    b2, r2 = gf1colour.chroma(red, turned)
    assert np.arctan2(r2, b2)[0] < np.arctan2(cr, cb)[0] - 0.1


def test_a_hue_turn_does_not_grow_with_the_gains_but_saturation_does():
    """Seen on the camera (GF1 test 6): the turn is taken from the plain colour, the saturation from the adjusted one."""
    rgb = np.array([[0.7, 0.4, 0.3], [0.2, 0.5, 0.6]])

    def added(gain, at):
        v = [0, 0, 0, 0] + [gain] * 4 + [0] * 24
        w = list(v)
        w[at:at + 12] = [20] * 12
        return np.array(gf1colour.chroma(rgb, w)) - np.array(gf1colour.chroma(rgb, v))
    assert np.allclose(added(56, 20), added(112, 20))
    assert np.allclose(2 * added(56, 8), added(112, 8))


@needs_stock
def test_the_places_are_the_patchers_tables():
    known = {(s, e) for s, e, what in patcher.FILM_TABLES if what == "colour"}
    ours = [gf1colour.places(m, level, light) for m in gf1colour.TABLES for level in range(5) for light in range(2)]
    assert {(a, a + 16) for a, _ in ours} | {(b, b + 24) for _, b in ours} == known
    assert len(set(ours)) == 60 and set(gf1colour.TABLES) == {m for m in gf1.MODES if not m.endswith("-bw")}


@needs_stock
def test_the_limits_hold_every_stock_table():
    for mode in gf1colour.TABLES:
        for level in range(5):
            for light in range(2):
                at = gf1colour.places(mode, level, light)
                v = gf1colour.read(image(), at)
                assert np.all(v >= gf1colour.LOW) and np.all(v <= gf1colour.HIGH), (mode, level, light)
                assert gf1colour.pack(v) == (image()[at[0]:at[0] + 16], image()[at[1]:at[1] + 24])


@needs_stock
@pytest.mark.parametrize("mode", gf1colour.TABLES)
def test_no_change_gives_the_base_tables(mode):
    assert all(m.new == m.old for m in made("Off", mode, mode))
    assert gf1colour.edits(made("Off", mode, mode)) == ""
    for m in made("Off", mode):
        assert m.new == gf1colour.read(image(), gf1colour.places("standard", m.level, m.light == "daylight"))


@needs_stock
@pytest.mark.parametrize("look", ["Portra400", "Velvia", "ClassicNeg", "Vision250D"])
def test_a_look_comes_nearer_and_stays_in_the_limits(look):
    for m in made(look, "dynamic"):
        assert m.after < 0.6 * m.before, (look, m.level, m.light)
        assert np.all(m.new >= gf1colour.LOW) and np.all(m.new <= gf1colour.HIGH)


@needs_stock
def test_strong_saturation_and_a_strong_turn_do_not_meet():
    """Teal Orange went wrong where they did (GF1 tests 5 and 6)."""
    for m in made("TealOrange", "dynamic"):
        v = np.array(m.new, float)
        assert np.all(v[8:20] * np.abs(v[20:]) <= gf1colour.BOTH + 150), (m.level, m.light)


@needs_stock
def test_the_patcher_takes_the_edits(tmp_path):
    text = tmp_path / "edits.txt"
    text.write_text(gf1colour.edits(made("Portra400", "dynamic")), encoding="utf-8")
    out = patcher.deframe(patcher.patch(stock(), patcher.read_edits(text), None))
    for m in made("Portra400", "dynamic"):
        assert gf1colour.read(out, m.at) == m.new


def toned(offsets, name="Portra400", shadows=False):
    look = looks.Look(**{**LOOKS[name].__dict__, "toning": offsets})
    curves = gf1.make(image(), gf1.tone(e_p2(), look), "nostalgic")
    return look, gf1colour.toning(e_p2(), look, curves, gf1colour.make(image(), e_p2(), look, curves, "nostalgic"), shadows)


@needs_stock
@pytest.mark.parametrize("name", ["Kodachrome", "Ektachrome", "Velvia"])
def test_toning_as_gains_comes_nearer(name):
    look, t = toned(LOOKS[name].toning, name)
    assert any(t.gains) and t.left < gf1colour.WORTH * t.asked
    side = np.sign(np.array(look.toning[:3]) + look.toning[3:])
    assert np.sign(t.gains[0]) == side[0] and np.sign(t.gains[1]) == side[2]
    assert gf1colour.gains(look, t) == tuple(
        round((1 + w / 1000) * (1 + g / 100) * 1000) - 1000 for w, g in zip(look.warmth, t.gains))


@needs_stock
def test_opposite_tints_get_no_gains():
    look, t = toned((-30, 0, 30, 30, 0, -30))
    assert t.gains == (0, 0) and t.left == t.asked > 1
    assert gf1colour.gains(look, t) == look.warmth


@needs_stock
@pytest.mark.parametrize("name", ["Ektachrome", "Velvia"])
def test_black_levels_help_a_shadow_tint(name):
    plain, both = (toned(LOOKS[name].toning, name, s)[1] for s in (False, True))
    assert plain.levels == (0, 0) and any(both.levels)
    assert both.left < plain.left - gf1colour.LEVEL_WORTH * plain.asked
    assert np.sign(both.levels[1]) == -np.sign(LOOKS[name].toning[2])  # a level up darkens


@needs_stock
def test_black_levels_and_other_tints():
    teal = toned((-30, 0, 30, 30, 0, -30), shadows=True)[1]
    assert teal.levels[1] < 0 < teal.levels[0] and teal.gains[0] > 0  # red darker in the shadows, up in the highlights
    assert max(map(abs, toned((-100, 0, 100, 0, 0, 0), shadows=True)[1].levels)) <= patcher.LEVEL_MOST
    kodachrome = [toned(LOOKS["Kodachrome"].toning, "Kodachrome", s)[1] for s in (False, True)]
    assert kodachrome[0] == kodachrome[1]  # a highlight tint gains too little to touch the RAW file
    assert toned((0,) * 6, shadows=True)[1].levels == (0, 0)


def test_a_lower_black_level_lifts_its_own_channel_everywhere_alike():
    grey = np.array([[100.0, 100, 100], [12000, 12000, 12000]])
    lift = gf1colour.warmed(grey, (0, 0), (-8, 0)) - gf1colour.warmed(grey, (0, 0))
    assert np.allclose(lift[0], lift[1]) and lift[0, 0] > 10 and np.abs(lift[0, 1:]).max() < 1


@needs_stock
def test_no_toning_and_strong_toning():
    assert toned((0,) * 6)[1] == gf1colour.Toning((0, 0), 0.0, 0.0)
    assert max(map(abs, toned((100, 0, -100, 100, 0, -100))[1].gains)) <= gf1colour.GAIN_MOST


@needs_stock
def test_the_flat_tint_of_a_black_and_white_look():
    def flat(*offsets):
        return gf1colour.flat_tint(e_p2(), looks.Look(**{**LOOKS["TriX"].__dict__, "toning": offsets}))
    assert flat(0, 0, 0, 0, 0, 0) == (0, 0)
    red, blue = flat(20, 0, -20, 20, 0, -20)
    assert red > 0 > blue


def test_black_and_white_has_no_colour():
    assert not gf1colour.fits(LOOKS["TriX"], "dynamic") and not gf1colour.fits(LOOKS["Portra400"], "dynamic-bw")
    assert gf1colour.fits(LOOKS["Portra400"], "dynamic")
    assert not any("tone only" in n for n in gf1.notes(LOOKS["Portra400"], "dynamic", True))
