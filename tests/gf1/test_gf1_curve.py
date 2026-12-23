"""A look's tone as GF1 film mode curves (looklab/gf1.py). Portra 400 in Dynamic ran on a camera (GF1 test 1)."""

from functools import cache

import pytest
from conftest import stock_image
from test_gf1 import needs_stock, stock

pytest.importorskip("numpy")
import numpy as np

from looklab import camera, gf1, looks
from lumixfw import patch as patcher

LOOKS = {x.id: x for x in looks.load()}


@cache
def image() -> bytes:
    return gf1.body(stock())


def straight() -> camera.Camera:
    """A camera whose curves do nothing."""
    return camera.Camera([np.linspace(0, 1, 256)] * camera.CURVE_N)


@cache
def e_p2() -> camera.Camera:
    return camera.Camera.from_stock(stock_image())


@needs_stock
def test_the_curve_addresses_are_the_patchers_tables():
    places = {s for s, e, what in patcher.FILM_TABLES if e - s == gf1.SIZE}
    ours = [at for five in gf1.MODES.values() for at in five]
    assert len(ours) == len(set(ours)) == 40 and set(ours) == places


@needs_stock
def test_every_stock_curve_decodes_and_encodes_back():
    for five in gf1.MODES.values():
        for at in five:
            raw = image()[at:at + gf1.SIZE]
            curve = gf1.decode(raw)
            assert gf1.encode(curve) == raw
            assert curve.x[-1] >= 16384 and 512 <= curve.y[-1] <= 528
            assert max(curve.words) <= gf1.WORD_MAX


@needs_stock
@pytest.mark.parametrize("mode", gf1.MODES)
def test_no_change_gives_the_stock_bytes(mode):
    t = gf1.tone(straight(), LOOKS["Off"])
    made = gf1.make(image(), t, mode, mode)
    assert all(m.new == m.old for m in made)
    assert "=" not in gf1.edits(made, [])


@needs_stock
def test_a_look_goes_over_standard_unless_told():
    """A look that changes nothing makes another mode's curves Standard's, level by level."""
    for m, at in zip(gf1.make(image(), lambda v: v, "nature"), gf1.MODES["standard"]):
        assert gf1.encode(m.new) == image()[at:at + gf1.SIZE]


@needs_stock
def test_the_black_and_white_layout_follows_standard():
    for m, at in zip(gf1.make(image(), lambda v: v, "dynamic-bw"), gf1.MODES["standard"]):
        want = gf1.decode(image()[at:at + gf1.SIZE])
        assert m.new.shifts == m.old.shifts
        assert np.all(np.abs(m.new.at(m.new.x[:16]) - want.at(m.new.x[:16])) <= 0.5)
        assert m.new.y[-1] in (514, 515) and not any(m.new.words[16:])  # as the stock ones


def curve_adj(v: int, h10: int, s10: int) -> int:
    """fovea's main_curve_adj for one 10-bit value, written out from main_curve_px.c."""
    y = (v * 32768 + 511) // 1023
    n = 32768 - y
    yn = y * n >> 15
    lo, hi = (yn * n >> 15) * 27 // 4, (yn * y >> 15) * 27 // 4
    num = h10 * hi - s10 * lo
    d = int(num / 32) * (30 * 1023 // 10)
    return v + (d + 512000) // 1024000 if d >= 0 else v - (-d + 512000) // 1024000


@pytest.mark.parametrize("high, low", [(2.5, 3.0), (-3.5, 0.5), (-1.0, 0.0), (4, -4)])
def test_highlight_and_shadow_match_the_reference(high, low):
    look = looks.parse("A", {"label": "A", "tag": "A", "menu": "A", "curve": {"highlight": high, "shadow": low},
                             "matrix": [[4096, 0, 0], [0, 4096, 0], [0, 0, 4096]]})
    v = np.arange(1024)
    want = np.array([curve_adj(int(i), round(10 * high), round(10 * low)) for i in v])
    got = gf1.tone(straight(), look)(v / 1023) * 1023
    assert np.max(np.abs(got - want)) < 1


def test_the_tone_of_the_looks():
    grey = np.linspace(0, 1, 256)
    for look in LOOKS.values():
        out = gf1.tone(e_p2(), look)(grey)
        assert np.all(np.diff(out) >= 0) and out[0] >= 0 and out[-1] <= 1, look.id
        # without Highlight, Shadow and maps it is what the E-P2 model shows for a grey
        if not look.curve and not look.maps:
            model = e_p2().look(np.repeat(grey[:, None], 3, 1), LOOKS["Off"], developed=(look.picture.get("contrast", 0), 0))
            assert np.max(np.abs(out - model[:, 1])) < 0.002, look.id


@needs_stock
@pytest.mark.parametrize("mode", gf1.MODES)
def test_every_look_makes_curves_the_patcher_takes(mode, tmp_path):
    text = tmp_path / "edits.txt"
    for look in LOOKS.values():
        made = gf1.make(image(), gf1.tone(e_p2(), look), mode)
        for m in made:
            assert all(0 <= w <= gf1.WORD_MAX for w in m.new.words)
            assert m.new.shifts == m.old.shifts
            if not look.maps:
                assert m.miss < 3 and not m.capped, look.id
        text.write_text(gf1.edits(made, gf1.notes(look, mode)), encoding="utf-8")
        got = patcher.read_edits(text)
        for at, new in got:
            assert len(new) == 56 and patcher._outside_tables(at, at + 56) is None
    out = patcher.deframe(patcher.patch(stock(), got, None))
    for m in made:
        assert gf1.decode(out[m.at:m.at + gf1.SIZE]) == m.new


@needs_stock
def test_a_lifted_black_is_held_and_caught_up():
    """CoralHaze asks for a step the stock curves never take: it is held, and the later ones make it good."""
    made = gf1.make(image(), gf1.tone(e_p2(), LOOKS["CoralHaze"]), "dynamic")
    for m in made:
        assert m.capped and max(m.new.words) == gf1.WORD_MAX
        assert abs(m.new.y[-1] - 512 * 930 / 1023) < 2


def test_edit_files(tmp_path):
    f = tmp_path / "a.txt"
    f.write_text("# a note\n\n0x7fa00e = 1234  # why\n")
    with pytest.raises(patcher.Gf1Error):
        f.with_name("b.txt").write_text("nonsense\n")
        patcher.read_edits(f.with_name("b.txt"))
    assert patcher.read_edits(f) == [(0x7FA00E, b"\x12\x34")]


def test_notes():
    assert any("black and white" in n for n in gf1.notes(LOOKS["TriX"], "dynamic"))
    assert not any("black and white" in n for n in gf1.notes(LOOKS["TriX"], "dynamic-bw"))
    assert any("Standard B&W" in n for n in gf1.notes(LOOKS["Portra400"], "standard"))
    with pytest.raises(gf1.CurveError):
        gf1.body(b"no")
