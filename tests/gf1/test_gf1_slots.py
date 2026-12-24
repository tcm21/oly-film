"""The GF1 slots file, its builds and the page's server (looklab/gf1slots.py)."""

import hashlib
import json
import threading
import urllib.error
import urllib.request

import pytest
from conftest import stock_image
from test_gf1 import needs_stock, stock

np = pytest.importorskip("numpy")
pytest.importorskip("scipy")
pytest.importorskip("PIL")

from looklab import camera, gf1, gf1colour, gf1slots, looks  # noqa: E402
from lumixfw import patch as patcher  # noqa: E402

TEXT = gf1slots.SLOTS.read_text(encoding="utf-8")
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
    for name in filter(None, gf1slots.parse(TEXT).picks.values()):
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
@pytest.mark.parametrize("picks, gains", [
    ({"nostalgic": "Portra400"}, (102, 96)),
    ({"nostalgic": "Bleach"}, (100, 100)),  # a look without warmth must not get Panasonic's
    ({"vibrant": "Portra400"}, (108, 90))])  # Nostalgic original: untouched
def test_warmth_goes_into_nostalgic(maker, tmp_path, picks, gains):
    maker.build(file(tmp_path, **picks), tmp_path / "out")
    data = patcher.deframe((tmp_path / "out" / "GF1__122.bin").read_bytes())
    assert tuple(data[patcher.NOSTALGIC_WB:][:2]) == gains


@needs_stock
def test_what_the_page_says_about_warmth(maker):
    def text(mode, name):
        return maker.notes(mode, maker.find(name))["text"]
    assert "auto white balance only" in text("nostalgic", "Portra400")
    assert "is not in it: set" in text("dynamic", "Portra400")
    assert "warmth" not in text("nostalgic", "Bleach")


@needs_stock
def test_what_the_page_says_about_toning(maker):
    def text(mode, name):
        return maker.notes(mode, maker.find(name))["text"]
    assert "part of its toning is in it with auto white balance only" in text("nostalgic", "Velvia")
    assert "; its toning is not in it: set" in text("vibrant", "Velvia")
    assert "with part of its toning, is in it" in text("nostalgic", "Kodachrome")
    assert "toning" not in text("nostalgic", "Portra400") + text("dynamic-bw", "TriX")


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
