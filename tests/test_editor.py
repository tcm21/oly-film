"""The look editor (looklab/editor.py)."""

import io
import json
import threading
import urllib.error
import urllib.request

import pytest

np = pytest.importorskip("numpy")
pytest.importorskip("scipy")
pytest.importorskip("PIL")
from PIL import Image  # noqa: E402

from conftest import STOCK, stock_image  # noqa: E402

from looklab import camera, card, cube, editor, export, looks  # noqa: E402

FLASHED = looks.load()
LOOKS = {x.id: x for x in FLASHED}


@pytest.fixture(scope="module")
def model():
    stock_image()
    return camera.Camera.from_stock(STOCK.read_bytes())


@pytest.fixture
def session(model, tmp_path):
    return editor.Session(model, FLASHED, tmp_path / "edits")


@pytest.mark.parametrize("look", FLASHED, ids=lambda x: x.id)
def test_the_sliders_give_back_every_look(look):
    controls = editor.controls_of(look)
    assert editor.matrix_of(controls) == look.matrix
    assert editor.picture_of(controls) == look.picture
    assert editor.curve_of(controls) == {k: v for k, v in look.curve.items() if v}
    assert editor.toning_of(controls) == list(look.toning)


@pytest.mark.parametrize("look", FLASHED, ids=lambda x: x.id)
def test_a_look_through_the_editor_keeps_all_it_holds(session, look):
    """Sliders, then the look file the editor writes: nothing the look holds is lost."""
    data, back = session._look(editor.controls_of(look), "Same", look.label, look.tag, look.menu)
    for field in ("matrix", "picture", "toning", "warmth", "grain_level", "grain_size", "halation",
                  "cce", "fx_blue", "wb_shift", "maps"):
        assert getattr(back, field) == getattr(look, field), field
    assert {k: v for k, v in back.curve.items() if v} == {k: v for k, v in look.curve.items() if v}


def test_every_slider_keeps_greys():
    controls = dict(editor.controls_of(LOOKS["Gold200"]), strength=137.0, hue=23.0)
    controls["mix"][2] += 11.3
    matrix = editor.matrix_of(controls)
    assert [sum(matrix[r:r + 3]) for r in (0, 3, 6)] == [4096] * 3
    none = editor.matrix_of(dict(controls, strength=0.0))
    assert max(abs(none[k] - none[k + 3]) for k in range(6)) <= 1


@pytest.mark.parametrize("ident", ["Gold200", "Pro400H", "TriX", "Cinestill", "Velvia", "Vision250D", "ReggiePortra"])
def test_the_preview_is_the_model(session, model, ident):
    got = session.render(0, editor.controls_of(LOOKS[ident]))
    np.testing.assert_allclose(got, export.render(model, LOOKS[ident], session.photos[0].rgb), atol=1e-9)


@pytest.mark.parametrize("look", FLASHED, ids=lambda x: x.id)
def test_the_sliders_hold_every_looks_warmth(look):
    assert editor.warmth_of(editor.controls_of(look)) == look.warmth


def test_warmth_warms_the_preview(session):
    controls = editor.controls_of(LOOKS["Off"])
    plain = session.render(0, controls)
    warm = session.render(0, dict(controls, warmth=[60, -60]))
    cool = session.render(0, dict(controls, warmth=[-60, 60]))
    mean = lambda a: a.reshape(-1, 3).mean(0)
    assert mean(warm)[0] > mean(plain)[0] > mean(cool)[0]
    assert mean(warm)[2] < mean(plain)[2] < mean(cool)[2]
    np.testing.assert_allclose(session.render(0, dict(controls, warmth=[0, 0])), plain)
    np.testing.assert_allclose(session.render(0, {k: v for k, v in controls.items() if k != "warmth"}), plain)


def test_warmth_is_saved_and_checked(session):
    controls = dict(editor.controls_of(LOOKS["Gold200"]), warmth=[25, -45])
    path = session.save(controls, "Warm", "Warm", "WARM", "WARM", "Gold200")
    assert looks.parse("Warm", looks.read_file(path)).warmth == (25, -45)
    assert "edits/Warm" in session.starts() and editor.controls_of(session.starts()["edits/Warm"])["warmth"] == [25, -45]
    path = session.save(dict(controls, warmth=[0, 0]), "Plain", "Plain", "PLN", "PLAIN", "Gold200")
    assert "warmth" not in looks.read_file(path)
    for bad in ([looks.WARMTH_MAX + 1, 0], ["x", 0], [1]):
        with pytest.raises(editor.EditError):
            session.save(dict(controls, warmth=bad), "Bad", "Bad", "BAD", "BAD", "Gold200")


def test_sharpness_and_every_saturation_step_reach_the_card(session):
    for step in (-2, -1, 0, 1, 2):
        controls = dict(editor.controls_of(LOOKS["Gold200"]), sharpness=step, saturation=step)
        _, info = session.preview(0, controls)
        assert info["warnings"] == []
        path = session.save(controls, "Steps", "Steps", "STEP", "STEPS", "Gold200")
        look = looks.parse("Steps", looks.read_file(path))
        assert (look.picture["sharpness"], look.picture["saturation"]) == (step, step)
        assert f"|{step},{look.picture['contrast']},{step}|" in card.generate(FLASHED, [("Gold200", look)])
    controls = dict(editor.controls_of(LOOKS["Portra400"]), sharpness=None)
    assert "sharpness" not in editor.picture_of(controls)


def test_saving_keeps_what_the_card_takes(session, tmp_path):
    controls = editor.controls_of(LOOKS["Gold200"])
    controls["strength"] = 90.0
    path = session.save(controls, "Mine", "Mine", "MINE", "MINE", "Gold200")
    look = looks.parse("Mine", looks.read_file(path))
    card.check_range(FLASHED, [("Gold200", look)], camera.CAM)
    assert look.matrix == editor.matrix_of(controls)
    assert "edits/Mine" in session.starts()
    for bad in (dict(controls, strength=900.0),):
        with pytest.raises((looks.LookError, editor.EditError)):
            session.save(bad, "Loud", "Loud", "LOUD", "LOUD", "Gold200")
    with pytest.raises(looks.LookError):
        session.save(controls, "../up", "Mine", "MINE", "MINE", "Gold200")
    assert sorted(p.name for p in (tmp_path / "edits").iterdir()) == ["Mine.json"]


def test_the_export_has_the_warmth(session, model):
    controls = dict(editor.controls_of(LOOKS["Gold200"]), warmth=[40, -60])
    name, data, left = session.export(controls, "Mine", "Mine", "cube")
    assert name == "Mine.cube" and not any("warmth" in x for x in left)
    path = session.out.parent / "Mine.cube"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    table = cube.read(path)
    assert table.size == editor.EXPORT_CUBE_SIZE and table.title == "E-P2 Mine"
    _, plain, _ = session.export(dict(controls, warmth=[0, 0]), "Mine", "Mine", "cube")
    path.write_bytes(plain)
    plain_table = cube.read(path)
    warm, cool = (t.apply(np.array([[0.5, 0.5, 0.5]]))[0] for t in (table, plain_table))
    assert warm[0] > cool[0] and warm[2] < cool[2]
    # the cube is what the preview shows, up to the table's grid
    got = table.apply(session.photos[0].rgb[::7, ::7])
    assert np.abs(got - session.render(0, controls)[::7, ::7]).mean() < 0.005  # clipped corners aside


def test_the_export_as_xmp_and_its_refusals(session):
    name, data, left = session.export(editor.controls_of(LOOKS["Portra400"]), "Portra", "Portra", "xmp")
    text = data.decode()
    assert name == "E-P2 Portra.xmp" and "crs:RGBTable" in text and "E-P2 Portra" in text
    assert not any("warmth" in x for x in left)
    for bad in (dict(kind="png"), dict(ident="../up"), dict(ident="")):
        args = dict(controls=editor.controls_of(LOOKS["Off"]), ident="Mine", label="Mine", kind="cube") | bad
        with pytest.raises((editor.EditError, looks.LookError)):
            session.export(**args)


def test_the_export_over_the_server(session):
    server = editor.server(session, 0, STOCK)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{server.server_address[1]}"
    body = json.dumps({"controls": editor.controls_of(LOOKS["Gold200"]), "id": "Gold_x", "label": "Gold", "kind": "cube"}).encode()
    try:
        request = urllib.request.Request(base + "/export", data=body, headers={"X-EP2": "1"})
        with urllib.request.urlopen(request, timeout=60) as r:
            assert r.headers["X-File"] == "Gold_x.cube" and r.read().count(b"\n") > 33 ** 3
        with pytest.raises(urllib.error.HTTPError) as e:
            urllib.request.urlopen(urllib.request.Request(base + "/export", data=body), timeout=30)
        assert e.value.code == 403
    finally:
        server.shutdown()
        server.server_close()


def test_a_jpeg_that_is_not_the_cameras_is_refused(session):
    other = io.BytesIO()
    Image.new("RGB", (32, 32)).save(other, "JPEG")
    with pytest.raises(editor.EditError):
        session.add_photo(other.getvalue(), "other.jpg")


def test_the_server(session):
    server = editor.server(session, 0, STOCK)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{server.server_address[1]}"

    def ask(path, data=None, **headers):
        request = urllib.request.Request(base + path, data=data, headers=headers)
        try:
            with urllib.request.urlopen(request, timeout=30) as r:
                return r.status, r.headers, r.read()
        except urllib.error.HTTPError as e:
            return e.code, e.headers, e.read()

    try:
        assert b"look editor" in ask("/")[2]
        state = json.loads(ask("/state")[2])
        body = json.dumps({"photo": 0, "controls": state["starts"][0]["controls"]}).encode()
        status, headers, image = ask("/render", body, **{"X-EP2": "1"})
        assert status == 200 and image[:2] == b"\xff\xd8"
        assert json.loads(headers["X-Info"])["warnings"] == []
        assert ask("/render", body)[0] == 403
        assert ask("/state", Host="elsewhere.example")[0] == 403
        assert ask("/render", b"{}", **{"X-EP2": "1"})[0] == 400
        assert ask("/picture?photo=7")[0] == 400
    finally:
        server.shutdown()
        server.server_close()


def test_slots_flashed_and_own(session, tmp_path):
    controls = editor.controls_of(LOOKS["Gold200"])
    controls["strength"] = 90.0
    session.save(controls, "Mine", "Mine", "MINE", "MINE", "Gold200")
    pick = session.pick_state()
    assert len(pick["now"]) == 8 and [o["key"] for o in pick["own"]] == ["edits/Mine"]
    files, has_lks = session.pick(pick["now"])
    assert not has_lks and [f.name for f in files] == ["FILMFX.CFG"]
    text = files[0].read_text()
    assert [f"filmlook.slot{n + 1}={x}" for n, x in enumerate(pick["now"])] == [
        line for line in text.splitlines() if line.startswith("filmlook.slot")]
    assert "filmlook.debuglog=off" in text
    picks = [*pick["now"][:7], "edits/Mine"]
    files, has_lks = session.pick(picks)
    assert has_lks and [f.name for f in files] == ["FILMFX.CFG", "FILMFX.LKS"]
    assert files[0].read_text().splitlines().count("filmlook.slot8=Mine") == 1
    assert session.pick(pick["now"])[0][0].parent.joinpath("FILMFX.LKS").exists() is False
    for bad in ([*pick["now"][:7], pick["now"][0]], [*pick["now"][:7], "Nope"], pick["now"][:7]):
        with pytest.raises(looks.LookError):
            session.pick(bad)


def test_highlight_shadow_and_toning_change_the_preview(session):
    controls = editor.controls_of(LOOKS["Off"])
    plain = session.render(0, controls)
    curved = session.render(0, dict(controls, curve={"highlight": 2.5, "shadow": -1.5}))
    toned = session.render(0, dict(controls, toning=[0, 0, 0, 40, 0, 0]))
    assert np.abs(curved - plain).mean() > 0.005 and np.abs(toned - plain).mean() > 0.001
    assert editor.curve_of({"curve": {"highlight": 0.04, "shadow": 0.0}}) == {}
    assert editor.curve_of({"curve": {"highlight": 1.26}}) == {"highlight": 1.3}


@pytest.mark.parametrize("bad", [{"curve": {"highlight": 4.1}}, {"curve": {"shadow": "x"}},
                                 {"toning": [0, 0, 0, 0, 0, 101]}, {"toning": [1, 2]}])
def test_curve_and_toning_out_of_range_are_refused(session, bad):
    controls = dict(editor.controls_of(LOOKS["Off"]), **bad)
    with pytest.raises(editor.EditError):
        session.render(0, controls)


def test_a_curve_or_toning_has_no_warning_now(session):
    """Camera test 64 passed the plugin that reads them from the card."""
    controls = dict(editor.controls_of(LOOKS["Off"]), curve={"shadow": -1.0}, toning=[0, 0, 0, 10, 0, 0])
    _, info = session.preview(0, controls)
    assert info["warnings"] == []


def test_a_saved_look_writes_its_curve_and_toning_to_the_card(session):
    controls = editor.controls_of(LOOKS["Velvia"])
    controls["curve"] = {"highlight": -2.0, "shadow": 1.0}
    path = session.save(controls, "Tuned", "Tuned", "TUNE", "TUNED", "Velvia")
    look = looks.parse("Tuned", looks.read_file(path))
    assert look.curve == {"highlight": -2.0, "shadow": 1.0} and look.toning == LOOKS["Velvia"].toning
    text = card.generate(FLASHED, [("Velvia", look)])
    back = card.read(FLASHED, text)[[x.id for x in FLASHED].index("Velvia")]
    assert back.id == "Tuned" and back.curve == look.curve and back.toning == look.toning


def test_the_export_has_the_curve(session):
    plain = editor.controls_of(LOOKS["Cinestill"])
    _, data, _ = session.export(plain, "Mine", "Mine", "cube")
    _, flat, _ = session.export(dict(plain, curve={}), "Mine", "Mine", "cube")
    assert data != flat
    _, _, left = session.export(plain, "Mine", "Mine", "cube")
    assert any("film grain" in x for x in left) == bool(LOOKS["Cinestill"].grain_level)
