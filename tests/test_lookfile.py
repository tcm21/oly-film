"""The card file of looks: what looklab writes (looklab/card.py), the plugin's parser
(plugin/filmlook/lookfile.c, built for the host) reads."""

import ctypes
import dataclasses
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

from looklab import __main__, card, looks

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "plugin" / "filmlook"
LOOKS = looks.load()
IDS = [x.id for x in LOOKS]
MINE = dataclasses.replace(LOOKS[3], id="MyFilm", label="My Film", menu="MY FILM",
                           matrix=(1024, 0, 3072, 0, 4096, 0, 3072, 0, 1024),
                           picture={"contrast": 0, "saturation": 0})


class Entry(ctypes.Structure):
    _fields_ = [("id", ctypes.c_char * 15), ("label", ctypes.c_char * 15), ("menu", ctypes.c_char * 8),
                ("mat", ctypes.c_int16 * 9), ("tone", ctypes.c_int8 * 3), ("warmth", ctypes.c_int16 * 2),
                ("curve", ctypes.c_int8 * 2), ("toning", ctypes.c_int8 * 6)]


class Stats(ctypes.Structure):
    _fields_ = [("applied", ctypes.c_uint32), ("refused", ctypes.c_uint32), ("version", ctypes.c_bool)]


@pytest.fixture(scope="module")
def lib(tmp_path_factory):
    gcc = shutil.which("gcc")
    if not gcc:
        pytest.skip("no host gcc")
    so = tmp_path_factory.mktemp("lookfile") / "lookfile.so"
    subprocess.run([gcc, "-shared", "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror", "-o", str(so),
                    str(SRC / "lookfile.c")], check=True)
    return ctypes.CDLL(str(so))


def flashed():
    """The table the plugin starts from: film_looks.h, as main.c copies it."""
    header = (SRC / "film_looks.h").read_text()

    def block(name: str) -> str:
        return re.search(name + r"\[MAIN_FILM_N\](?:\[\d\])? = \{\n(.*?)\n\};", header, re.S).group(1)

    ids = re.findall(r'"([^"]*)"', block("main_film_ids"))
    labels = re.findall(r'"([^"]*)"', block("main_film_labels"))
    menus = re.findall(r'"([^"]*)"', header.split("MAIN_FILM_MENU_NAMES \\\n")[1].split("\n")[0])
    rows = {name: [[int(v) for v in r.split(",")] for r in re.findall(r"\{ (.*?) \}", block(name))]
            for name in ("main_film_mat", "main_film_tones", "main_film_warmth", "main_film_curves",
                         "main_film_toning_pm")}
    table = (Entry * len(ids))()
    for k, e in enumerate(table):
        e.id, e.label, e.menu = ids[k].encode(), labels[k].encode(), menus[k].encode()
        e.mat[:] = rows["main_film_mat"][k]
        e.tone[:] = rows["main_film_tones"][k][:3]
        e.warmth[:] = rows["main_film_warmth"][k]
        # main.c: 127 is a look with no curve
        e.curve[:] = [0 if v == 127 else v for v in rows["main_film_curves"][k]]
        e.toning[:] = rows["main_film_toning_pm"][k]
    return table, ids


def apply(lib, text: str):
    table, ids = flashed()
    names = (ctypes.c_char_p * len(ids))(*[i.encode() for i in ids])
    st = Stats()
    raw = text.encode()
    lib.lookfile_apply(raw, len(raw), table, names, len(ids), ctypes.byref(st))
    return table, st


def values(table):
    return [(e.id, e.label, e.menu, list(e.mat), list(e.tone), list(e.warmth), list(e.curve), list(e.toning))
            for e in table]


def as_table(entries: list[looks.Look]):
    return [(x.id.encode(), x.label.encode(), x.menu.encode(), list(x.matrix),
             [x.picture.get(k, card.KEEP) for k in card.TONES], list(x.warmth),
             [round(10 * x.curve.get(k, 0)) for k in card.CURVES], list(x.toning)) for x in entries]


def test_the_flashed_table_is_the_look_files():
    assert values(flashed()[0]) == as_table(LOOKS)


def test_every_flashed_look_written_to_the_file_changes_nothing(lib):
    text = card.generate(LOOKS, [(x.id, x) for x in LOOKS[1:]])
    table, st = apply(lib, text)
    assert (st.version, st.applied, st.refused) == (True, len(LOOKS) - 1, 0)
    assert values(table) == values(flashed()[0])


def test_the_plugin_reads_what_ep2look_writes(lib):
    text = card.generate(LOOKS, [("Velvia", MINE)])
    table, st = apply(lib, text)
    assert (st.applied, st.refused) == (1, 0)
    want = card.read(LOOKS, text)
    assert values(table) == as_table(want)
    assert [x.id for x in want] == [i if i != "Velvia" else "MyFilm" for i in IDS]


GOOD = "Velvia|MyFilm|My Film|MY FILM|4096,0,0,0,4096,0,0,0,4096|127,-2,2"


@pytest.mark.parametrize("line", [
    GOOD.replace("Velvia|", "Off|"),
    GOOD.replace("Velvia|", "Nothing|"),
    GOOD.replace("MyFilm", "Gold200"),        # another look's id
    GOOD.replace("MyFilm", "My Film"),
    GOOD.replace("MyFilm", "A" * 15),
    GOOD.replace("|My Film|", "|" + "A" * 15 + "|"),
    GOOD.replace("|MY FILM|", "|MY FILMS|"),
    GOOD.replace("|MY FILM|", "|MY+FILM|"),   # not in the on-screen font
    GOOD.replace("|MY FILM|", "||"),
    GOOD.replace("0,0,4096|", "0,4096|"),     # eight values
    GOOD.replace("0,0,4096|", "0,0,4095|"),   # a row not 4096
    GOOD.replace("127,-2,2", "127,-3,2"),
    GOOD.replace("127,-2,2", "3,0,0"),
    GOOD.replace("127,-2,2", "0,0"),
    GOOD + "|",
    GOOD + "|38",             # one warmth value
    GOOD + "|38,40,0",
    GOOD + "|301,0",
    GOOD + "|0,-301",
    GOOD + "|a,0",
    GOOD + "|0,0|-41,0",       # Highlight and Shadow past -4..4
    GOOD + "|0,0|0,41",
    GOOD + "|0,0|0,a",
    GOOD + "|0,0|0,0|1,2,3,4,5",      # five toning values
    GOOD + "|0,0|0,0|101,0,0,0,0,0",  # past +-100 per mille
    GOOD + "|0,0|0,0|0,0,0,0,0,0|0",  # a tenth field
])
def test_a_wrong_entry_leaves_the_flashed_look(lib, line):
    table, st = apply(lib, f"looks=1\n{line}\n")
    assert (st.applied, st.refused) == (0, 1)
    assert values(table) == values(flashed()[0])
    with pytest.raises(looks.LookError):
        card.read(LOOKS, f"looks=1\n{line}\n")


def test_warmth_is_optional_and_comes_with_the_entry(lib):
    plain, st = apply(lib, f"looks=1\n{GOOD}\n")
    assert (st.applied, st.refused) == (1, 0)
    assert list(plain[IDS.index("Velvia")].warmth) == [0, 0]
    warm = dataclasses.replace(MINE, warmth=(38, -40))
    text = card.generate(LOOKS, [("Velvia", warm)])
    assert text.count("|38,-40") == 1
    table, st = apply(lib, text)
    assert (st.applied, st.refused) == (1, 0)
    assert list(table[IDS.index("Velvia")].warmth) == [38, -40]
    assert card.read(LOOKS, text)[IDS.index("Velvia")].warmth == (38, -40)
    assert "|38" not in card.generate(LOOKS, [("Velvia", MINE)])  # none without warmth: older files


def test_a_look_that_replaces_a_warm_one_does_not_keep_its_warmth(lib):
    table, _ = apply(lib, f"looks=1\n{GOOD}\n")
    assert list(table[IDS.index("Velvia")].warmth) == [0, 0]


def test_a_look_from_the_file_without_curve_or_toning_has_none(lib):
    table, ids = flashed()
    at = ids.index("Cinestill")
    table[at].curve[:] = [-35, 5]
    table[at].toning[:] = [1, 2, 3, 4, 5, 6]
    names = (ctypes.c_char_p * len(ids))(*[i.encode() for i in ids])
    raw = f"looks=1\n{GOOD.replace('Velvia|', 'Cinestill|')}\n".encode()
    lib.lookfile_apply(raw, len(raw), table, names, len(ids), ctypes.byref(Stats()))
    assert list(table[at].curve) == [0, 0] and list(table[at].toning) == [0] * 6


def test_highlight_shadow_and_toning_from_the_file(lib):
    text = card.generate(LOOKS, [("Velvia", dataclasses.replace(MINE, warmth=(0, 0), curve={"highlight": -3.5, "shadow": 0.5},
                                                              toning=(-10, 0, 20, 30, -5, 0)))])
    assert text.count("|0,0|-35,5|-10,0,20,30,-5,0") == 1
    table, st = apply(lib, text)
    assert (st.applied, st.refused) == (1, 0)
    entry = table[IDS.index("Velvia")]
    assert list(entry.curve) == [-35, 5] and list(entry.toning) == [-10, 0, 20, 30, -5, 0]
    got = card.read(LOOKS, text)[IDS.index("Velvia")]
    assert got.curve == {"highlight": -3.5, "shadow": 0.5} and got.toning == (-10, 0, 20, 30, -5, 0)


def test_curve_alone_writes_warmth_as_a_pad(lib):
    text = card.generate(LOOKS, [("Velvia", dataclasses.replace(MINE, warmth=(0, 0), curve={"shadow": -1.0}))])
    assert text.count("|0,0|0,-10") == 1 and "|0,0,0,0,0,0" not in text
    table, st = apply(lib, text)
    assert (st.applied, st.refused) == (1, 0)
    assert list(table[IDS.index("Velvia")].curve) == [0, -10]


def test_a_good_entry_and_a_second_for_the_same_look(lib):
    table, st = apply(lib, f"# mine\r\n\r\nlooks=1\r\n{GOOD}\r\n{GOOD.replace('MyFilm', 'Other')}")
    assert (st.applied, st.refused) == (1, 1)
    assert table[IDS.index("Velvia")].id == b"MyFilm"


@pytest.mark.parametrize("text", ["", "looks=2\n" + GOOD, GOOD, " looks=1\n" + GOOD])
def test_without_the_version_line_nothing_is_applied(lib, text):
    table, st = apply(lib, text)
    assert (st.version, st.applied) == (False, 0)
    assert values(table) == values(flashed()[0])


def test_the_size_limit():
    source = (SRC / "lookfile.h").read_text()
    assert f"#define LOOKFILE_BUF {card.SIZE_LIMIT}u" in source
    with pytest.raises(looks.LookError):
        card.read(LOOKS, "looks=1\n" + "#" * card.SIZE_LIMIT)


def test_the_camera_can_load_the_file_name():
    """fat_load_file keeps a name only if its characters 5-8 parse above 0 (cameras/ep2/arch/file.c)."""
    stem, ext = card.NAME.split(".")
    assert f'"C:\\\\{card.NAME}"' in (SRC / "lookfile.h").read_text()
    v = 0
    for c in (stem.ljust(8) + ext)[4:8]:
        if not "0" <= c <= "f":
            break
        v = (v << 4) + (int(c, 16) if c in "0123456789abcdefABCDEF" else 0)
    assert v > 0


def test_the_command_writes_the_file(tmp_path, monkeypatch):
    pytest.importorskip("numpy")
    mine = tmp_path / "MyFilm.json"
    mine.write_text(looks.dumps({"label": "My Film", "tag": "MY", "menu": "MY FILM",
                                 "matrix": [list(MINE.matrix[r:r + 3]) for r in (0, 3, 6)]}))
    out = tmp_path / card.NAME
    monkeypatch.setattr(sys, "argv", ["looklab", "card", f"Gold200={mine}", "--out", str(out)])
    __main__.main()
    assert card.read(LOOKS, out.read_text())[3].id == "MyFilm"


def test_the_command_refuses_a_matrix_another_look_has(tmp_path, monkeypatch):
    pytest.importorskip("numpy")
    twin = tmp_path / "Twin.json"
    twin.write_text(looks.dumps({"label": "Twin", "tag": "T", "menu": "TWIN",
                                 "matrix": [list(LOOKS[IDS.index("TriX")].matrix[r:r + 3]) for r in (0, 3, 6)]}))
    monkeypatch.setattr(sys, "argv", ["looklab", "card", f"Gold200={twin}", "--out", str(tmp_path / "x")])
    with pytest.raises(SystemExit, match="cannot tell them apart"):
        __main__.main()


def test_the_command_refuses_a_matrix_past_the_flashed_looks(tmp_path, monkeypatch):
    pytest.importorskip("numpy")
    wild = tmp_path / "Wild.json"
    wild.write_text(looks.dumps({"label": "Wild", "tag": "W", "menu": "WILD",
                                 "matrix": [[12288, -8192, 0], [0, 4096, 0], [0, 0, 4096]]}))
    monkeypatch.setattr(sys, "argv", ["looklab", "card", f"Gold200={wild}", "--out", str(tmp_path / "x")])
    with pytest.raises(SystemExit, match="leaves the picture stock"):
        __main__.main()
    assert not (tmp_path / "x").exists()


def test_the_xz1_natural_card_look_carries_its_warmth(lib):
    xz1 = looks.parse("XZ1Natural", looks.read_file(ROOT / "cardlooks" / "XZ1Natural.json"))
    assert xz1.warmth == (38, 40)
    text = card.generate(LOOKS, [("Portra400", xz1)])
    table, st = apply(lib, text)
    assert (st.applied, st.refused) == (1, 0)
    assert list(table[IDS.index("Portra400")].warmth) == [38, 40]
