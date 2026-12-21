"""The look files (looks/) and the header generated from them."""

import json
import shutil

import pytest

from looklab import header, looks
from looklab.__main__ import HEADER

# the camera's look numbers: FL_SLOT in plugin/filmlook/main.c goes by this order
IDS = """Off Portra400 ReggiePortra Gold200 Ultramax Kodachrome Ektachrome Ektar100 Velvia Superia
ReggieSuperia Pro400H ClassicNeg Cinestill Vision250D RoseMatte CoralHaze Nineties ColdStatic
TealOrange Bleach Aerochrome TriX HP5 AcrosR Ortho""".split()


def test_header_is_generated_from_the_look_files():
    """After changing a file in looks/, run `uv run looklab header`."""
    assert header.generate(looks.load()) == HEADER.read_text(encoding="ascii")


def test_look_order():
    assert [x.id for x in looks.load()] == IDS


GOOD = {"label": "A look", "tag": "A", "menu": "A", "matrix": [[4096, 0, 0], [0, 4096, 0], [0, 0, 4096]]}
RISING = dict.fromkeys("rgby", list(range(65)))


def test_the_smallest_look():
    x = looks.parse("A", GOOD)
    assert (x.picture, x.curve, x.wb_shift, x.grain_level, x.maps) == ({}, {}, (0, 0), 0, None)
    assert x.warmth == (0, 0)


@pytest.mark.parametrize("change, message", [
    ({"matrix": [[4095, 0, 0], [0, 4096, 0], [0, 0, 4096]]}, "sums to 4095"),
    ({"matrix": [[4096.0, 0, 0], [0, 4096, 0], [0, 0, 4096]]}, "not an integer"),
    ({"label": "fifteen letters"}, "at most 14"),
    ({"label": 'a "quote"'}, "plain ASCII"),
    ({"tag": "LONGER"}, "at most 4"),
    ({"menu": "ULTRAMAX"}, "at most 7"),
    ({"picture": {"contrast": 3}}, "contrast"),
    ({"picture": {"noise_filter": "low"}}, "noise_filter"),
    ({"curve": {"shadow": 0.25}}, "in tenths"),
    ({"contrast": 1}, "unknown key contrast"),
    ({"maps": {**RISING, "g": [1] + [0] * 64}}, "falls"),
    ({"maps": RISING, "toning": {"shadow": [1, 0, -1]}}, "a look with maps"),
    ({"warmth": [301, 0]}, "warmth"),
    ({"warmth": [0, -301]}, "warmth"),
    ({"warmth": [38]}, "warmth"),
    ({"warmth": [38.0, 0]}, "not an integer"),
])
def test_bad_look_is_refused(change, message):
    with pytest.raises(looks.LookError, match=message):
        looks.parse("A", {**GOOD, **change})


@pytest.mark.parametrize("name, text, message", [
    ("Stray.json", json.dumps(GOOD), "does not list Stray"),
    ("index.json", '["Off", "Off"]', "an id twice"),
    ("index.json", json.dumps(IDS + ["Gone"]), "Gone.json"),
    ("Off.json", '{"tag": "", "tag": ""}', "a key twice"),
])
def test_bad_look_folder_is_refused(tmp_path, name, text, message):
    shutil.copytree(looks.LOOKS_DIR, tmp_path / "looks")
    (tmp_path / "looks" / name).write_text(text)
    with pytest.raises(looks.LookError, match=message):
        looks.load(tmp_path / "looks")
