"""The GF1 slots file, its builds and the page's server (looklab/gf1slots.py)."""

import hashlib
import json
import re
import tomllib
import threading
import urllib.error
import urllib.request
from pathlib import Path

import pytest
from conftest import stock_image
from test_gf1 import needs_stock, stock

np = pytest.importorskip("numpy")
pytest.importorskip("scipy")
pytest.importorskip("PIL")

from looklab import camera, gf1, gf1colour, gf1slots, looks  # noqa: E402
from lumixfw import cardlooks, flashpower, isomax, minshutter  # noqa: E402
from lumixfw import patch as patcher  # noqa: E402

KEPT = gf1slots.SLOTS.read_text(encoding="utf-8")
# The tests set everything under the slots themselves, whatever the kept file has.
TEXT = re.sub(r'(?m)^(bw|manual|open_gate|looks) = "[^"]*"', r'\1 = ""', re.sub(r"(?m)^menu = \[.*\]", "menu = []", KEPT)).replace("shadows = true", "shadows = false").replace("min_shutter = true", "min_shutter = false").replace("off_is_max = true", "off_is_max = false").replace("set_power = true", "set_power = false")
EMPTY = dict.fromkeys(gf1slots.NAMES, "")

pytestmark = pytest.mark.xdist_group("gf1slots")  # one process: `maker` keeps what it has worked out


@pytest.fixture(scope="module")
def maker(tmp_path_factory):
    return gf1slots.Maker(camera.Camera.from_stock(stock_image()), stock(), own=tmp_path_factory.mktemp("edits"))


def file(tmp_path, last=0x31, **picks):
    path = tmp_path / "gf1.toml"
    path.write_text(gf1slots.rewrite(TEXT, gf1slots.Slots({**EMPTY, **picks}, last)), encoding="utf-8", newline="\n")
    return path


def test_the_kept_file_is_good_and_names_known_looks():
    ids = {x.id for x in looks.load()}
    for name in filter(None, gf1slots.parse(KEPT).picks.values()):
        assert name in ids or name.endswith(".json")


def test_rewriting_keeps_the_comments():
    slots = gf1slots.Slots({**EMPTY, "smooth": "out/edits/My look.json", "dynamic-bw": "TriX"}, 0x41)
    new = gf1slots.rewrite(TEXT, slots)
    assert gf1slots.parse(new) == slots
    assert [x.partition("#")[2] for x in new.splitlines()] == [x.partition("#")[2] for x in TEXT.splitlines()]


@pytest.mark.parametrize("old, new", [
    ("[slots]", "[slot]"), ('vibrant = ""', ""), ('vibrant = ""', "vibrant = 3"), ('vibrant = ""', 'vivid = ""'),
    ("last_build", "first_build"), ("[slots]", "[slots"), ('vibrant = ""', 'vibrant = ""\nextra = ""')])
def test_a_bad_file_is_refused(old, new):
    text = gf1slots.rewrite(TEXT, gf1slots.Slots(EMPTY, 0x32))
    assert old in text
    with pytest.raises(gf1slots.SlotError):
        gf1slots.parse(text.replace(old, new, 1))


def test_a_name_cannot_break_out_of_the_file():
    with pytest.raises(gf1slots.SlotError):
        gf1slots.rewrite(TEXT, gf1slots.Slots({**EMPTY, "smooth": 'x"\nlast_build = 1'}, 0x32))


@needs_stock
def test_a_build_counts_and_repeats(maker, tmp_path):
    path = file(tmp_path, nostalgic="Portra400")
    got = maker.build(path, tmp_path / "out")
    image = (tmp_path / "out" / "GF1__122.bin").read_bytes()
    assert got["build"] == 0x32 and got["sha256"] == hashlib.sha256(image).hexdigest()
    assert gf1slots.parse(path.read_text(encoding="utf-8")).last_build == 0x32
    assert image == patcher.patch(stock(), patcher.read_edits(tmp_path / "out" / "edits.txt"), 0x32)
    maker.build(file(tmp_path, nostalgic="Portra400"), tmp_path / "again")
    assert (tmp_path / "again" / "GF1__122.bin").read_bytes() == image


@needs_stock
def test_the_check_against_the_last_image_on_the_camera(maker, tmp_path, monkeypatch):
    path = file(tmp_path, nostalgic="Portra400")
    got = maker.build(path, tmp_path / "out")
    known = tmp_path / "known.toml"
    known.write_text(f'[image]\nbuild = {got["build"]:#x}\nsha256 = "{got["sha256"]}"\ntest = "GF1 test 0"\n', encoding="utf-8")
    path = file(tmp_path, 0x35, nostalgic="Portra400")  # other images were built since
    before = path.read_bytes()
    monkeypatch.setattr(Path, "write_bytes", None)  # it writes nothing
    monkeypatch.setattr(Path, "write_text", None)
    assert maker.check(path, known) == f"identical to image 0x32 of GF1 test 0, sha256 {got['sha256']}"
    assert path.read_bytes() == before
    monkeypatch.undo()
    with pytest.raises(gf1slots.SlotError, match="different from image 0x32 of GF1 test 0"):
        maker.check(file(tmp_path, 0x35, nostalgic="Velvia"), known)


def test_the_record_of_the_last_image_on_the_camera():
    image = tomllib.loads(gf1slots.KNOWN.read_text(encoding="utf-8"))["image"]
    assert set(image) == {"build", "sha256", "test"} and re.fullmatch("[0-9a-f]{64}", image["sha256"])
    assert patcher.STOCK_BUILD < image["build"] <= gf1slots.parse(KEPT).last_build  # that one was built from the kept file


@needs_stock
def test_every_slot_at_once(maker, tmp_path):
    picks = dict(zip(EMPTY, ["Ektar100", "Kodachrome", "Gold200", "ClassicNeg", "Portra400", "Velvia", "TriX", "HP5"]))
    maker.build(file(tmp_path, last=0x40, **picks), tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    assert patcher.header(data)["build"] == 0x41
    for mode, name in picks.items():
        curves, colours = maker.make(mode, maker.find(name))
        assert all(gf1.decode(data[m.at:m.at + gf1.SIZE]) == m.new for m in curves)
        assert all(gf1colour.read(data, c.at) == c.new for c in colours) and bool(colours) != mode.endswith("-bw")


@needs_stock
@pytest.mark.parametrize("picks, own, table", [
    ({"nostalgic": "Portra400"}, (100, 100), {4: (131, 123)}),
    ({"nostalgic": "Bleach"}, (100, 100), None),  # a look without warmth must not get Panasonic's, and needs no code
    ({"vibrant": "Portra400", "dynamic-bw": "TriX"}, (108, 90), {5: (131, 123)}),  # Nostalgic original: untouched
    ({"dynamic": "Gold200", "nature": "Portra400", "nostalgic": "Bleach"}, (100, 100), {1: (132, 122), 2: (131, 123)})])
def test_warmth_goes_into_every_slot(maker, tmp_path, picks, own, table):
    maker.build(file(tmp_path, **picks), tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    assert tuple(data[patcher.NOSTALGIC_WB:][:2]) == own
    room = slice(patcher.GAINS_AT, patcher.GAINS_AT + patcher.GAINS_ROOM)
    if table is None:
        assert data[room] == maker.image[room]
    else:
        assert data[room] == (patcher.GAINS_CODE + bytes(v for m in range(9) for v in table.get(m, (128, 128)))).ljust(200, b"\xcb")


@needs_stock
@pytest.mark.parametrize("picks", [{"vibrant": "Velvia"}, {"smooth": "Portra400", "smooth-bw": "HP5"}, {"dynamic": "TealOrange"}])
def test_a_look_gets_no_exposure_shift_and_an_original_keeps_it(maker, tmp_path, picks):
    maker.build(file(tmp_path, **picks), tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    for mode, at in patcher.EXPOSURE_AT.items():
        assert data[at:at + 2] == (b"\xcb\xcb" if mode in picks else maker.image[at:at + 2])


@needs_stock
def test_what_the_page_says_about_warmth_and_toning(maker):
    def text(mode, name):
        return maker.notes(mode, maker.find(name))["text"]
    assert text("nostalgic", "Portra400").endswith("; its warmth or coolness is in it")
    assert text("dynamic", "Portra400").endswith("; its warmth or coolness is in it")
    assert "warmth" not in text("nostalgic", "Bleach")
    assert "; part of its toning is in it" in text("vibrant", "Velvia")
    assert "with part of its toning, is in it" in text("nostalgic", "Kodachrome")
    assert "toning" not in text("nostalgic", "Portra400") + text("dynamic-bw", "TriX")


@needs_stock
def test_without_the_code_the_adjustment_is_named(maker):
    assert "is not in it: set" in gf1.warmth_note(maker.image, (20, -40), "dynamic", False)
    assert "Panasonic's own warmth" in gf1.warmth_note(maker.image, (20, -40), "nostalgic", False)


@needs_stock
def test_the_preview_shows_the_warmth(maker, tmp_path):
    session = gf1slots.Session(maker, file(tmp_path), tmp_path / "out")
    session.photos.append(photo(maker))
    grey = np.full((1, 1, 3), 3000.0)
    assert np.allclose(gf1colour.warmed(grey, (0, 0)), grey)
    red, green, blue = gf1colour.warmed(grey, (20, -40))[0, 0] / 3000
    assert red > 1.01 and blue < 0.97 and abs(green - 1) < 0.005
    mine = maker.own / "Warm.json"
    text = (looks.LOOKS_DIR / "Portra400.json").read_text(encoding="ascii")
    try:
        mine.write_text(text, encoding="ascii")
        warm = session.preview(0, "nature", mine.as_posix())
        look = json.loads(text)
        look["warmth"] = [0, 0]
        mine.write_text(json.dumps(look), encoding="ascii")
        plain = session.preview(0, "nature", mine.as_posix())
    finally:
        mine.unlink()
    assert (warm[..., 0] - warm[..., 2]).mean() > (plain[..., 0] - plain[..., 2]).mean() + 0.01


def tinted(tmp_path, tint, **picks):
    path = file(tmp_path, **picks)
    path.write_text(path.read_text(encoding="utf-8").replace('\nbw = ""', f'\nbw = "{tint}"'), encoding="utf-8", newline="\n")
    return path


@needs_stock
@pytest.mark.parametrize("tint, raw", [("sepia", "1300f000"), ("8,-6", "0800fa00")])
def test_a_black_and_white_tint_is_built_and_kept(maker, tmp_path, tint, raw):
    path = tinted(tmp_path, tint, **{"dynamic-bw": "TriX"})
    maker.build(path, tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    assert data[patcher.BW_TINT:][:4].hex() == raw
    slots = gf1slots.parse(path.read_text(encoding="utf-8"))
    assert (slots.bw_tint, slots.last_build) == (tint, 0x32)


@needs_stock
def test_a_file_without_a_tint_section_builds_the_same(maker, tmp_path):
    path = file(tmp_path, **{"dynamic-bw": "TriX"})
    text = path.read_text(encoding="utf-8")
    old = tmp_path / "old.toml"
    old.write_text(text[:text.index("[tint]")] + text[text.index("[image]"):], encoding="utf-8", newline="\n")
    assert gf1slots.parse(old.read_text(encoding="utf-8")) == gf1slots.parse(text)
    assert maker.build(old, tmp_path / "a")["sha256"] == maker.build(path, tmp_path / "b")["sha256"]


@needs_stock
def test_black_levels_only_when_asked_for(maker, tmp_path):
    path = file(tmp_path, vibrant="Velvia", nature="Portra400")
    room = slice(patcher.LEVELS_HOOK_AT, patcher.LEVELS_AT + patcher.LEVELS_ROOM)
    maker.build(path, tmp_path / "off")
    assert patcher.deframe((tmp_path / "off" / "GF1__122.bin").read_bytes())[room] == maker.image[room]
    path.write_text(path.read_text(encoding="utf-8").replace("shadows = false", "shadows = true"), encoding="utf-8", newline="\n")
    maker.build(path, tmp_path / "on")
    levels = maker.toning("vibrant", maker.find("Velvia"), True).levels
    data = patcher.deframe((tmp_path / "on" / "GF1__122.bin").read_bytes())
    assert any(levels)
    assert all(data[at:at + len(new)] == new for at, new in patcher.levels({"vibrant": levels}))
    assert gf1slots.parse(path.read_text(encoding="utf-8")).shadows
    session = gf1slots.Session(maker, path, tmp_path / "out")
    assert "black levels" in maker.notes("vibrant", maker.find("Velvia"), session.shadows())["text"]
    session.photos.append(photo(maker))
    on = session.preview(0, "vibrant", "Velvia")
    path.write_text(path.read_text(encoding="utf-8").replace("shadows = true", "shadows = false"), encoding="utf-8", newline="\n")
    assert np.abs(on - session.preview(0, "vibrant", "Velvia")).max() > 0.002


def with_movies(path, manual="", size=""):
    text = path.read_text(encoding="utf-8")
    text = text.replace('manual = ""', f'manual = "{manual}"', 1).replace('open_gate = ""', f'open_gate = "{size}"', 1)
    path.write_text(text, encoding="utf-8", newline="\n")
    return path


@needs_stock
@pytest.mark.parametrize("picks", [{}, {"nature": "Portra400"}])
@pytest.mark.parametrize("manual, size", [("c1", ""), ("", "1344x1008"), ("c1", "960x720")])
def test_movie_changes_are_built_and_kept(maker, tmp_path, picks, manual, size):
    path = with_movies(file(tmp_path, **picks), manual, size)
    got = maker.build(path, tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    for wanted, edits in (manual, patcher.manual_movies()), (size, patcher.open_gate(size or "960x720")):
        assert all(data[at:at + len(new)] == (new if wanted else maker.image[at:at + len(new)]) for at, new in edits)
    assert len(got["more"]) == bool(manual) + bool(size) and got["slots"][-len(got["more"]):] == got["more"]
    slots = gf1slots.parse(path.read_text(encoding="utf-8"))
    assert (slots.manual, slots.open_gate, slots.last_build) == (manual, size, 0x32)
    session = gf1slots.Session(maker, path, tmp_path / "out")
    session.save({**EMPTY, "vibrant": "Velvia"}, session.state()["version"])  # as the page does
    slots = gf1slots.parse(path.read_text(encoding="utf-8"))
    assert (slots.manual, slots.open_gate, slots.picks["vibrant"]) == (manual, size, "Velvia")


@needs_stock
def test_movies_stay_panasonics_unless_asked(maker, tmp_path):
    path = file(tmp_path, nature="Portra400")
    text = path.read_text(encoding="utf-8")
    old = tmp_path / "old.toml"
    old.write_text(text[:text.index("[movie]")] + text[text.index("[image]"):], encoding="utf-8", newline="\n")
    assert gf1slots.parse(old.read_text(encoding="utf-8")) == gf1slots.parse(text)
    assert maker.build(old, tmp_path / "a")["sha256"] == maker.build(path, tmp_path / "b")["sha256"]
    data = patcher.deframe((tmp_path / "b" / "GF1__122.bin").read_bytes())
    for at, new in patcher.manual_movies() + patcher.open_gate("960x720"):
        assert data[at:at + len(new)] == maker.image[at:at + len(new)]


@pytest.mark.parametrize("old, new", [('manual = ""', 'manual = "c2"'), ('manual = ""', "manual = true"), ('open_gate = ""', 'open_gate = "1280x960"'),
                                      ('open_gate = ""', "full_hd = true")])
def test_a_bad_movie_section_is_refused(old, new):
    with pytest.raises(gf1slots.SlotError, match="movie"):
        gf1slots.parse(TEXT.replace(old, new, 1))


@pytest.mark.parametrize("bad", ["shadows = 1", "highlights = true"])
def test_a_bad_toning_section_is_refused(bad):
    with pytest.raises(gf1slots.SlotError, match="toning"):
        gf1slots.parse(TEXT.replace("shadows = false", bad))


@pytest.mark.parametrize("bad", ["blue", "40,0", "1", "1,2,3"])
def test_a_bad_tint_is_refused(tmp_path, bad):
    with pytest.raises(gf1slots.SlotError, match="tint"):
        gf1slots.parse(tinted(tmp_path, bad).read_text(encoding="utf-8"))


@needs_stock
def test_a_tint_in_the_preview_and_after_a_save(maker, tmp_path):
    path = tinted(tmp_path, "sepia")
    session = gf1slots.Session(maker, path, tmp_path / "out")
    session.photos.append(photo(maker))
    shown = session.preview(0, "dynamic-bw", "TriX")
    assert (shown[..., 0] > shown[..., 2]).all()
    assert np.ptp(session.preview(0, "dynamic-bw", ""), -1).max() == 0
    session.save({**EMPTY, "smooth-bw": "HP5"}, session.state()["version"])
    assert gf1slots.parse(path.read_text(encoding="utf-8")).bw_tint == "sepia"


@needs_stock
def test_the_nearest_white_balance_adjustment(maker):
    assert gf1.adjust(maker.image, (0, 0)) == ""
    near = {name: gf1.adjust(maker.image, w) for name, w in
            {"warm": (100, -80), "cool": (-80, 100), "magenta": (80, 80), "green": (-60, -60)}.items()}
    assert near["warm"][0] == "A" and near["cool"][0] == "B"
    assert "M" in near["magenta"] and "G" in near["green"]


@needs_stock
@pytest.mark.parametrize("picks", [{}, {"dynamic": "TriX"}, {"dynamic-bw": "Velvia"}, {"smooth": "NoSuchLook"}])
def test_a_build_that_makes_no_sense_changes_nothing(maker, tmp_path, picks):
    path = file(tmp_path, **picks)
    before = path.read_bytes()
    with pytest.raises(gf1slots.SlotError):
        maker.build(path, tmp_path / "out")
    assert path.read_bytes() == before and not (tmp_path / "out" / "GF1__122.bin").exists()


@needs_stock
def test_a_look_of_your_own(maker, tmp_path):
    mine = maker.own / "Mine.json"
    mine.write_text((looks.LOOKS_DIR / "Velvia.json").read_text(encoding="ascii"), encoding="ascii")
    try:
        key = mine.as_posix()
        assert key in maker.choices()
        assert maker.edits({"vibrant": key}).splitlines()[1:] == maker.edits({"vibrant": "Velvia"}).splitlines()[1:]
    finally:
        mine.unlink()


@needs_stock
@pytest.mark.parametrize("mode", ["standard", "vibrant"])
def test_a_picture_can_be_undone(maker, mode):
    tables = gf1colour.read(maker.image, gf1colour.places(mode, gf1slots.MIDDLE, 1))
    q = gf1colour.samples()
    shown = gf1colour.to_rgb(gf1colour.picture(q, tables))
    keep = np.all((shown > 0) & (shown < 1), -1)
    back = gf1slots.undo(shown[keep], tables)
    assert np.quantile(np.abs(gf1colour.picture(back, tables) - gf1colour.picture(q[keep], tables)), 0.99) < 0.004


def photo(maker, light=1):
    rgb = np.random.default_rng(3).uniform(0.2, 0.7, (12, 16, 3))
    return gf1slots.Photo("p.jpg", rgb, light, maker.image)


@needs_stock
def test_previews(maker, tmp_path):
    session = gf1slots.Session(maker, file(tmp_path), tmp_path / "out")
    session.photos.append(photo(maker))
    assert np.abs(session.preview(0, "standard", "") - session.photos[0].rgb).max() < 0.02
    grey = session.preview(0, "dynamic-bw", "TriX")
    assert np.ptp(grey, -1).max() == 0
    assert np.abs(session.preview(0, "nostalgic", "Portra400") - session.preview(0, "nostalgic", "")).mean() > 0.02
    with pytest.raises(gf1slots.SlotError, match="not a GF1 JPEG"):
        session.add_photo(b"no", "no.jpg")


@needs_stock
def test_the_page(maker, tmp_path):
    path = file(tmp_path)
    session = gf1slots.Session(maker, path, tmp_path / "out")
    httpd = gf1slots.server(session, 0)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{httpd.server_address[1]}"

    def ask(where, body=None, headers=None):
        data = None if body is None else json.dumps(body).encode()
        request = urllib.request.Request(base + where, data, {"X-EP2": "1"} if headers is None else headers)
        with urllib.request.urlopen(request, timeout=60) as r:
            return r.read()

    def refused(*args, **kw):
        with pytest.raises(urllib.error.HTTPError) as e:
            ask(*args, **kw)
        return e.value.code, e.value.read().decode()
    try:
        assert b"GF1 look slots" in ask("/")
        state = json.loads(ask("/state"))
        picks = {**state["picks"], "vibrant": "Velvia"}
        assert refused("/save", {"picks": picks, "version": state["version"]}, headers={})[0] == 403
        assert refused("/state", headers={"Host": "elsewhere.example"})[0] == 403
        assert "cannot go in" in refused("/save", {"picks": {**picks, "smooth": "TriX"}, "version": state["version"]})[1]
        after = json.loads(ask("/save", {"picks": picks, "version": state["version"]}))
        assert gf1slots.parse(path.read_text(encoding="utf-8")).picks["vibrant"] == "Velvia" == after["picks"]["vibrant"]
        assert "changed outside" in refused("/save", {"picks": picks, "version": state["version"]})[1]
        built = json.loads(ask("/build", {"version": after["version"]}))
        assert built["built"]["build"] == 0x32 == built["state"]["last_build"]
        assert json.loads(ask("/notes", {"mode": "vibrant", "look": "Aerochrome"}))["miss"] > 10
    finally:
        httpd.shutdown()
        httpd.server_close()


@needs_stock
@pytest.mark.parametrize("how, picks", [("trial", {"nature": "Portra400"}), ("", {"nature": "Portra400"}), ("", {})])
def test_the_menu_row_is_built_with_looks_and_alone(maker, tmp_path, how, picks):
    path = with_card(file(tmp_path, **picks), how)
    path.write_text(path.read_text(encoding="utf-8").replace("min_shutter = false", "min_shutter = true"), encoding="utf-8", newline="\n")
    got = maker.build(path, tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    others = maker.card_edits(gf1slots.parse(path.read_text(encoding="utf-8"))) if how else []
    assert all(data[at:at + len(new)] == new for at, new in minshutter.merge(others))
    assert got["more"] == [gf1slots.SHUTTER]
    session = gf1slots.Session(maker, path, tmp_path / "out")
    session.save({**EMPTY, "vibrant": "Velvia"}, session.state()["version"])  # as the page does
    assert gf1slots.parse(path.read_text(encoding="utf-8")).min_shutter


@pytest.mark.parametrize("how", ["", "trial"])
@pytest.mark.parametrize("shutter", ["false", "true"])
def test_off_is_max_is_built_beside_the_others(maker, tmp_path, how, shutter):
    path = with_card(file(tmp_path), how)
    text = path.read_text(encoding="utf-8").replace("min_shutter = false", f"min_shutter = {shutter}")
    path.write_text(text.replace("off_is_max = false", "off_is_max = true"), encoding="utf-8", newline="\n")
    got = maker.build(path, tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    assert all(data[at:at + len(new)] == new for at, new in isomax.edits())
    assert got["more"] == [gf1slots.SHUTTER] * (shutter == "true") + [gf1slots.ISO_MAX]
    session = gf1slots.Session(maker, path, tmp_path / "out")
    session.save({**EMPTY, "vibrant": "Velvia"}, session.state()["version"])  # as the page does
    assert gf1slots.parse(path.read_text(encoding="utf-8")).off_is_max


@needs_stock
@pytest.mark.parametrize("how", ["", "trial"])
@pytest.mark.parametrize("shutter", ["false", "true"])
def test_the_flash_power_is_built_beside_the_others(maker, tmp_path, how, shutter):
    path = with_card(file(tmp_path), how)
    text = path.read_text(encoding="utf-8").replace("min_shutter = false", f"min_shutter = {shutter}").replace("off_is_max = false", "off_is_max = true")
    path.write_text(text.replace("set_power = false", "set_power = true"), encoding="utf-8", newline="\n")
    got = maker.build(path, tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    others = maker.card_edits(gf1slots.parse(path.read_text(encoding="utf-8"))) if how else []
    want = flashpower.merge((minshutter.merge(others) if shutter == "true" else others) + isomax.edits())
    assert all(data[at:at + len(new)] == new for at, new in want)
    assert got["more"] == [gf1slots.SHUTTER] * (shutter == "true") + [gf1slots.ISO_MAX, gf1slots.FLASH]
    session = gf1slots.Session(maker, path, tmp_path / "out")
    session.save({**EMPTY, "vibrant": "Velvia"}, session.state()["version"])  # as the page does
    assert gf1slots.parse(path.read_text(encoding="utf-8")).flash_power


@pytest.mark.parametrize("bad", ['set_power = "1/4"', "power = true"])
def test_a_bad_flash_section_is_refused(bad):
    with pytest.raises(gf1slots.SlotError, match="flash"):
        gf1slots.parse(TEXT.replace("set_power = false", bad))


@pytest.mark.parametrize("bad", ['min_shutter = "1/125"', "min_shutter = false\noff_is_maximum = true", "max_shutter = true"])
def test_a_bad_iso_auto_section_is_refused(bad):
    with pytest.raises(gf1slots.SlotError, match="iso_auto"):
        gf1slots.parse(TEXT.replace("min_shutter = false", bad))


def test_open_gate_is_an_experiment_and_off():
    assert gf1slots.parse(KEPT).open_gate == ""
    on = gf1slots.parse(KEPT.replace('open_gate = ""', 'open_gate = "1216x912"', 1))
    assert [name for name in gf1slots.movie_edits(on) if name.startswith("EXPERIMENTAL")]


# --- looks picked on the card (gf1slots.card_files, lumixfw/cardlooks.py) ------------------------

def with_card(path, how, standard_bw=""):
    text = path.read_text(encoding="utf-8").replace('\nlooks = ""', f'\nlooks = "{how}"')
    if standard_bw:
        text = text.replace("[slots]\n", f'[slots]\nstandard-bw = "{standard_bw}"\n')
    path.write_text(text, encoding="utf-8", newline="\n")
    return path


def by_hand(path, **picks):
    """Slots written by hand: a path with a drive letter, too."""
    text = path.read_text(encoding="utf-8")
    for mode, name in picks.items():
        text = text.replace(f'\n{mode} = ""', f'\n{mode} = "{name}"')
    path.write_text(text, encoding="utf-8", newline="\n")
    return path


@pytest.fixture
def mine(maker):
    """A look of your own, with the name of a flashed one."""
    path = maker.own / "Portra400.json"
    path.write_text(json.dumps({**json.loads((looks.LOOKS_DIR / "Portra400.json").read_text(encoding="ascii")), "label": "Mine"}), encoding="ascii")
    yield path.as_posix()
    path.unlink()


@needs_stock
def test_an_image_for_the_card(maker, tmp_path):
    path = with_card(file(tmp_path, nature="Portra400", smooth="Velvia"), "on")
    got = maker.build(path, tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    inside = cardlooks.read(data)
    assert [x.id for x in inside] == [x.id for x in looks.load() if x.id != "Off"]
    first = data[cardlooks.STATE_AT:][:9]
    assert [inside[n - 1].id if n else "" for n in first] == ["", "", "Portra400", "Velvia", "", "", "", "", ""]
    assert data[cardlooks.LOAD_AT:][:5] != maker.image[cardlooks.LOAD_AT:][:5]
    assert data[0x7F9C00:0x7FABF7] == maker.image[0x7F9C00:0x7FABF7] and data[0x4A3640:0x4A3C4E] == maker.image[0x4A3640:0x4A3C4E]
    assert "until the dial" in got["slots"][-2] or "until the dial" in got["slots"][-1]
    portra = next(x for x in inside if x.id == "Portra400")
    curves, colours = maker.make("nostalgic", maker.find("Portra400"))
    assert portra.curves == b"".join(gf1.encode(c.new) for c in curves) and portra.gain == (131, 123)
    for c in colours:
        n = 2 * c.level + gf1colour.LIGHTS.index(c.light)
        assert (portra.colour[16 * n:][:16], portra.hue[24 * n:][:24]) == gf1colour.pack(c.new)


@needs_stock
def test_a_trial_image_has_the_picks_and_reads_no_card(maker, tmp_path, mine):
    path = by_hand(with_card(file(tmp_path, nature="Portra400"), "trial", "AcrosR"), smooth=mine)
    if ":" in mine:  # a build writes the file again, and refuses a drive letter there: as before
        edits = maker.card_edits(gf1slots.parse(path.read_text(encoding="utf-8")))
        data = bytearray(maker.image)
        for at, new in edits:
            data[at:at + len(new)] = new
        held = data[cardlooks.STATE_AT:][:9]
        assert [cardlooks.read(bytes(data))[n - 1].id for n in held if n] == ["Portra400", "Portra400_2", "AcrosR"]
        return
    got = maker.build(path, tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    ids = [x.id for x in cardlooks.read(data)]
    held = data[cardlooks.STATE_AT:][:9]
    assert {m: ids[n - 1] for m, n in zip(cardlooks.MODES, held) if n} == {"nature": "Portra400", "smooth": "Portra400_2", "standard-bw": "AcrosR"}
    assert data[cardlooks.LOAD_AT:][:5] == maker.image[cardlooks.LOAD_AT:][:5]
    assert "Standard B&W: AcrosR" in got["slots"]


def with_menu(path, *names):
    path.write_text(path.read_text(encoding="utf-8").replace("\nmenu = []", f"\nmenu = {json.dumps(names)}"), encoding="utf-8", newline="\n")
    return path


@needs_stock
def test_the_files_for_the_card(maker, tmp_path, mine):
    out = tmp_path / "card"
    out.mkdir()
    (out / "FILMFX.CFG").write_bytes(b"xzlook.vivid=TealOrange\r\ngf1look.nature=Velvia\r\n")
    def menu():
        lines = (out / "FILMFX.CFG").read_text(encoding="ascii").splitlines()
        assert lines[0] == "xzlook.vivid=TealOrange" and lines[-1] == "gf1look.name=on"
        assert [x.split("=")[0] for x in lines[1:-1]] == [f"gf1look.menu{n}" for n in range(1, len(lines) - 1)]
        return [x.split("=")[1] for x in lines[1:-1]]
    every = [x.id for x in looks.load() if x.id != "Off"]
    assert [p.name for p in maker.write_card(file(tmp_path, nature="Portra400"), out)] == ["FILMFX.CFG"]
    assert menu() == every
    # a look of your own in a film mode: it is offered too, in place of the last colour look
    path = by_hand(with_card(file(tmp_path, nature="Portra400"), "on", "Ortho"), smooth=mine)
    assert [p.name for p in maker.write_card(path, out)] == ["FILMFX.CFG", "FILMFX.LKG"]
    assert menu() == [x for x in every if x != "Aerochrome"] + ["Portra400_2"]
    entries = (out / "FILMFX.LKG").read_text(encoding="ascii").splitlines()[2:]
    assert len(entries) == 1 and entries[0].startswith("Aerochrome|Portra400_2|Mine|")
    # a list: only that, in that order
    maker.write_card(with_menu(file(tmp_path, nature="Gold200"), "Velvia", mine, "TriX", "Portra400"), out)
    assert menu() == ["Velvia", "Portra400_2", "TriX", "Portra400"] and (out / "FILMFX.LKG").exists()
    maker.write_card(with_menu(file(tmp_path), "Velvia"), out)
    assert menu() == ["Velvia"] and not (out / "FILMFX.LKG").exists()
    session = gf1slots.Session(maker, path, tmp_path / "out", tmp_path / "page")
    assert [p.endswith("FILMFX.CFG") for p in session.card(session.state()["version"])] == [True]


@needs_stock
def test_a_list_with_an_unknown_look(maker, tmp_path):
    with pytest.raises(gf1slots.SlotError, match="NoSuchLook"):
        maker.write_card(with_menu(file(tmp_path), "NoSuchLook"), tmp_path)


@needs_stock
@pytest.mark.parametrize("how, picks, extra", [("", {"nature": "Velvia"}, "AcrosR"), ("trial", {}, "Velvia"), ("trial", {"nature": "TriX"}, "")])
def test_a_card_image_that_makes_no_sense(maker, tmp_path, how, picks, extra):
    path = with_card(file(tmp_path, **picks), how, extra)
    before = path.read_bytes()
    with pytest.raises(gf1slots.SlotError):
        maker.build(path, tmp_path / "out")
    assert path.read_bytes() == before


@pytest.mark.parametrize("old, new", [('\nlooks = ""', '\nlooks = "yes"'), ("\nmenu = []", '\nmenu = "Velvia"'), ("\nmenu = []", "\nmenu = [3]")])
def test_a_bad_card_section_is_refused(old, new):
    assert old in TEXT
    with pytest.raises(gf1slots.SlotError, match="card"):
        gf1slots.parse(TEXT.replace(old, new))
