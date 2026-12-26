"""The settings files that go on the card (card/FILMFX.CFG, card/*/FILMFX.CFG) against the options
plugin/filmlook/main.c declares and the looks: the plugin ignores a line it does not know without a word,
so a typing error would only show on the camera. Read as sdk/lib/cfg.c reads them."""

import re

import pytest
from conftest import ROOT

from looklab import looks

FILES = sorted((ROOT / "card").rglob("FILMFX.CFG"))
SLOTS = [f"filmlook.slot{n}" for n in range(1, 9)]
FILE_MAX = 4096  # OLY_CFG_BUF: the file must be smaller


def options() -> dict[str, str]:
    """name -> BOOL, INT or ENUM (a look's id), from the declarations."""
    text = (ROOT / "plugin" / "filmlook" / "main.c").read_text(encoding="utf-8")
    found = {name: kind for kind, name in re.findall(r'^static OLY_CFG_(\w+)\(\w+, "([\w.]+)"', text, re.M)}
    return found | {f"filmlook.slot{n}": "ENUM" for n in re.findall(r"^FL_SLOT\((\d)\)", text, re.M)}


def problems(data: bytes) -> list[str]:
    ids = [x.id for x in looks.load()]
    kinds, out, slots = options(), [], {}
    if len(data) >= FILE_MAX:
        out.append("too large")
    for line in data.decode("ascii").split("\n"):
        name, equals, value = line.removesuffix("\r").partition("=")
        if not equals:
            continue
        kind = kinds.get(name)
        if kind is None:
            out.append(f"unknown option {name}")
        elif kind == "BOOL" and value not in ("on", "off"):
            out.append(f"{name}: not on or off: {value}")
        elif kind == "INT" and not re.fullmatch(r"-?\d+", value):
            out.append(f"{name}: not a number: {value}")
        elif kind == "ENUM" and value not in ids:
            out.append(f"{name}: no such look: {value}")
        if name in SLOTS:
            slots[name] = value
    if sorted(slots) != SLOTS:
        out.append("not all eight slots")
    if len(set(slots.values())) != len(slots) or "Off" in slots.values():
        out.append("a look twice, or Off in a slot")
    return out


def test_the_options_are_found():
    kinds = options()
    assert set(SLOTS) <= set(kinds)
    assert (kinds["filmlook.look"], kinds["filmlook.debuglog"], kinds["filmlook.wbr"]) == ("ENUM", "BOOL", "INT")


def test_there_are_files():
    assert ROOT / "card" / "FILMFX.CFG" in FILES and ROOT / "card" / "everyday" / "FILMFX.CFG" in FILES


@pytest.mark.parametrize("path", FILES, ids=lambda p: p.parent.name)
def test_the_plugin_takes_every_line(path):
    data = path.read_bytes()
    assert problems(data) == []
    # the log is for camera tests only: it writes to the card while pictures are taken
    assert b"filmlook.debuglog=off" in data.splitlines()


@pytest.mark.parametrize("old, new, message", [
    (b"slot3=TriX", b"slot3=Tri-X", "no such look: Tri-X"),
    (b"slot3=TriX", b"slot3=TriX ", "no such look"),
    (b"slot3=TriX", b"slot9=TriX", "unknown option filmlook.slot9"),
    (b"filmlook.slot3=TriX", b"", "not all eight slots"),
    (b"slot3=TriX", b"slot3=Gold200", "a look twice"),
    (b"debuglog=off", b"debuglog=0", "not on or off"),
    (b"debuglog=off", b"log=off", "unknown option filmlook.log"),
])
def test_a_wrong_line_is_found(old, new, message):
    data = (ROOT / "card" / "FILMFX.CFG").read_bytes()
    assert old in data
    assert message in "; ".join(problems(data.replace(old, new)))
