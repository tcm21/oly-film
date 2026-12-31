"""The power of the GF1's built-in flash, set with the rear dial in the quick menu (lumixfw/flashpower.py, lumixfw/flashpower/). Panasonic's
own functions take the keys, work out the flash and draw the menu in the simulator (fwsim.py). On the camera since image 0x42 (GF1 test 25)."""

import struct
from functools import cache

import pytest
from conftest import TOOLCHAIN, needs_toolchain
from fwsim import Firmware
from test_gf1 import STOCK, camera_accepts_checksums, needs_stock, stock
from test_gf1_card import LOOKS, firmware, image, plain

from lumixfw import cardlooks, flashpower, isomax, minshutter
from lumixfw import patch as gf1

KEPT, TTL, MOST = flashpower.KEPT, 0, max(flashpower.POWERS)
AUTO, AUTO_RED_EYE, FORCED, SLOW_RED_EYE, FORCED_RED_EYE, SLOW = 0, 1, 2, 3, 7, 8  # the flash setting
FLASH, OTHER_ROWS = 0x1D, (0x1A, 9, 2, 3)  # the quick menu's rows
KEYS, LEFT, RIGHT, ARROWS = 0x4004BCDF, 15, 16, (3, 4, 5, 6)  # the menu's function for messages, and the dial's keys
LIMIT = 573  # the strongest flash, a guide number times 100
POWER = [573, 405, 286, 202, 143, 99]  # a stop each; the last by GF1 test 25, not by the sum
SIGN = 0x2200  # the sign of the dial, a text


@cache
def beside(which: str) -> tuple:
    """The other changes that take over the same function."""
    looks = cardlooks.edits(LOOKS, {"nature": "Portra400"}, load=False) if "looks" in which else []
    return tuple(minshutter.merge(looks) if "shutter" in which else looks)


def build(which: str = "alone") -> tuple[bytes, bytes]:
    return image(list(beside(which))), image(flashpower.merge(list(beside(which))))


EVERY = pytest.mark.parametrize("which", ["alone", "shutter", "looks", "looks and shutter"])


# --- the module and the patcher ----------------------------------------------------------------

@needs_toolchain
def test_the_bytes_are_the_compiled_source(tmp_path):
    assert flashpower.compile_code(TOOLCHAIN.tool, tmp_path) == list(flashpower.code())


@needs_stock
def test_where_it_goes_is_blank_or_known():
    old = {0x07DB98: "821efaca86", 0x09893A: "ddd1faba3b", 0x36BAA0: "11bf0440", 0x36BAA8: "58bf0440", 0x5A3140: "82fcacae810074"}
    for at, new in flashpower.merge():
        was = plain()[at:at + len(new)]
        assert was == (bytes.fromhex(old.pop(at)) if at in old else b"\xff" * len(new))
    assert not old
    assert flashpower.OURS_AT >= minshutter.OURS_AT + len(dict(minshutter.code())[minshutter.OURS_AT])
    assert flashpower.OURS_AT + len(dict(flashpower.code())[flashpower.OURS_AT]) <= isomax.OURS_AT
    assert [struct.unpack_from("<I", plain(), at)[0] for at in (0x36BA9C, 0x36BAA4)] == [LEFT + 1, RIGHT + 1]
    for copy in 0x7F0000, 0x7F2000:  # the choice: 0 in the settings, and beside that of MIN. SHTR SPEED
        assert plain()[copy + KEPT - 0x74001CB4] == 0
    assert minshutter.KEPT < KEPT < 0x74003CAC


@needs_stock
@EVERY
def test_it_is_let_in_whole_or_not_at_all(which):
    others = list(beside(which))
    edits = flashpower.merge(others)
    raw = gf1.patch(stock(), edits, None)
    assert camera_accepts_checksums(raw) and gf1.deframe(raw)[:gf1.BODY] == image(edits)[:gf1.BODY]
    ours, rest = flashpower.split(edits)
    assert sorted(ours) == sorted(e for e in edits if e[0] in dict(flashpower.code())) and sorted(rest) == sorted(others)
    assert flashpower.split(others) == ([], others)
    for i, (at, new) in enumerate(edits):
        if at in dict(flashpower.code()):
            for wrong in [], [(at, new[:-1] + bytes([new[-1] ^ 1]))], [(at + 1, new)]:
                with pytest.raises(gf1.Gf1Error):
                    gf1.patch(stock(), edits[:i] + wrong + edits[i + 1:], None)


@needs_stock
def test_it_hands_on_only_to_what_is_there():
    for wrong in flashpower.split(flashpower.merge(list(beside("looks"))))[0], [*beside("looks"), *flashpower.merge()]:
        with pytest.raises(gf1.Gf1Error):
            gf1.patch(stock(), wrong, None)


@needs_stock
def test_the_command_makes_the_same(tmp_path, capsys):
    out = tmp_path / "GF1__122.bin"
    gf1.main(["patch", "--stock", str(STOCK), "--min-shutter", "--iso-max", "--flash-power", "--out", str(out)])
    assert out.read_bytes() == gf1.patch(stock(), flashpower.merge(minshutter.edits() + isomax.edits()))
    assert "FORCED FLASH ON in the quick menu" in capsys.readouterr().out


# --- the flash ---------------------------------------------------------------------------------

def fired(tmp_path, data: bytes, cases: list[tuple[int, int, int]]) -> list[tuple[int, ...]]:
    """(flash setting, kept, power as metered) -> firing time, ISO on top, how much is missing and whether it is enough, power. The end of
    Panasonic's FUN_7bc926fa, after its sums, up to where it hands the time to the hardware."""
    fw, got = Firmware(data), []
    fw.kernel()
    fw.spy(0x7BC94070)
    fw.frames = {**fw.frames, 0x7BC93140: (0xF0, 0x5C)}  # entered halfway, with the registers of the whole
    for setting, kept, power in cases:
        for at, value, size in (0x74275E93, setting, 1), (KEPT, kept, 1), (0x74275E82, 77, 2), (0x74275E88, 8, 2), (0x74276E33, 0, 1):
            fw.poke(at, value, size)
        fw.call(0x7BC93140, d0=power)
        got.append([fw.peek(at, size) for at, size in ((0x742B2398, 2), (0x74275E82, 2), (0x74275E90, 2), (0x74275E92, 1), (0x7400C5DC, 2))])
    fw.run(tmp_path)
    return [tuple(int.from_bytes(x.raw, "little") for x in row) for row in got]


@needs_stock
@needs_toolchain
def test_the_power_is_the_one_set_whatever_is_metered(tmp_path):
    before, after = build()
    metered = 50, 200, 450, 900
    got = fired(tmp_path, after, [(FORCED, kept, power) for kept in flashpower.POWERS for power in metered])
    each = [set(got[i:i + len(metered)]) for i in range(0, len(got), len(metered))]
    assert all(len(x) == 1 for x in each)
    shots = [x.pop() for x in each]
    assert [s[4] for s in shots] == POWER
    assert all(s[1:4] == (0, 0, 1) for s in shots)  # no ISO on top, nothing missing
    assert POWER == pytest.approx([LIMIT / 2 ** (n / 2) for n in range(MOST)], abs=3) and POWER[-1] > 94  # 94: the table's lowest point
    # the time is Panasonic's own for that power
    assert [s[0] for s in shots] == [s[0] for s in fired(tmp_path, before, [(FORCED, 0, power) for power in POWER])]
    assert [s[0] for s in shots] == sorted({s[0] for s in shots}, reverse=True) and shots[-1][0] > 128  # each shorter, none the shortest


@needs_stock
@needs_toolchain
def test_everything_else_flashes_as_before(tmp_path):
    before, after = build()
    cases = [(setting, kept, power) for setting in (AUTO, AUTO_RED_EYE, SLOW_RED_EYE, FORCED_RED_EYE, SLOW, 4, 5, 6, 9, 10) for kept in range(MOST + 1)
             for power in (50, 200, 450, 900)]
    cases += [(FORCED, kept, power) for kept in (TTL, MOST + 1, 0x80, 255) for power in (50, 200, 450, 900)]  # TTL, and a spoilt choice
    assert fired(tmp_path, before, cases) == fired(tmp_path, after, cases)


# --- the quick menu ----------------------------------------------------------------------------

def menu(fw: Firmware, row: int, value: int, kept: int, names: bool = True, info: bool = False, finder: bool = False) -> None:
    """The quick menu with the cursor there. `names`: the style that shows the values and their names beside the row."""
    for at, v, size in ((0x7412E7F4, 0x0B, 1), (0x7412F9F2, 10 if info else 3, 1), (0x7412E7D8, finder, 1), (0x7412FA4A, names if finder else 0, 1),
                        (0x7412FA4B, 0 if finder else names, 1), (0x74133778, 1, 4), (KEPT, kept, 1)):
        fw.poke(at, v, size)
    fw.call(0x4004BAF9, d0=0 if names and not info else 1)
    for at, v, size in (0x7412F88A, row, 2), (0x7412F88C, value, 2):
        fw.poke(at, v, size)


def key(fw: Firmware, code: int) -> list:
    """Row, value, power, and whether the names show, after a key."""
    fw.poke(0x7412E949, 0, 2)
    fw.call(KEYS, d0=0xF000002, d1=code)
    return [fw.peek(at, size) for at, size in ((0x7412F88A, 2), (0x7412F88C, 2), (KEPT, 1), (0x7412E949, 2))]


def values(rows: list) -> list[tuple[int, ...]]:
    return [tuple(int.from_bytes(x.raw, "little") for x in row) for row in rows]


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("finder", [False, True])
def test_the_dial_sets_the_power_on_forced_flash(tmp_path, finder):
    fw = firmware(build()[1])
    fw.kernel()
    menu(fw, FLASH, FORCED, TTL, finder=finder)
    up = [key(fw, RIGHT) for _ in range(MOST + 1)]
    menu(fw, FLASH, FORCED, MOST, finder=finder)
    down = [key(fw, LEFT) for _ in range(MOST + 1)]
    menu(fw, FLASH, FORCED, 200, finder=finder)  # a spoilt choice is TTL
    spoilt = key(fw, RIGHT)
    fw.run(tmp_path)
    assert values(up) == [(FLASH, FORCED, kept, 0x101) for kept in (*range(1, MOST + 1), TTL)]  # after the last the first again
    assert values(down) == [(FLASH, FORCED, kept, 0x101) for kept in (*range(MOST - 1, -1, -1), MOST)]
    assert values([spoilt])[0][2] == 1


@needs_stock
@needs_toolchain
def test_elsewhere_the_keys_are_panasonics(tmp_path):
    """Other rows and values, the arrows, and the two screens that show no name."""
    cases = [(dict(row=FLASH, value=v), k) for v in (AUTO, AUTO_RED_EYE, FORCED_RED_EYE, SLOW, SLOW_RED_EYE) for k in (LEFT, RIGHT)]
    cases += [(dict(row=r, value=FORCED), k) for r in OTHER_ROWS for k in (LEFT, RIGHT)]
    cases += [(dict(row=FLASH, value=FORCED), k) for k in ARROWS]
    cases += [(dict(row=FLASH, value=FORCED, **screen), k) for screen in ({"names": False}, {"info": True}, {"names": False, "finder": True}) for k in (LEFT, RIGHT, *ARROWS)]
    got = []
    for data in build():
        fw, rows = firmware(data), []
        fw.kernel()
        for where, code in cases:
            menu(fw, kept=2, **where)
            rows.append(key(fw, code))
        fw.run(tmp_path)
        got.append(values(rows))
    assert got[0] == got[1] and all(row[2] == 2 for row in got[1])


def written(fw: Firmware, value: int = FORCED, kept: int = 1) -> list:
    """The texts that the quick menu puts on the screen."""
    for at in 0x40195181, 0x7BCAD9A5, 0x7BCADDED, 0x7BCADDE4, 0x7BC4840B:  # the display's hardware; and a text is drawn
        fw.spy(at)
    fw.call(0x400A195B)
    menu(fw, FLASH, value, kept)
    fw.call(0x4004DC7E, d0=1)
    fw.call(0x40019331)
    fw.call(0x7BC4579C, a0=0x74134544, a1=0x7412FB6C, d0=0x1564)
    fw.calls()
    fw.call(0x400A19A7)
    return fw.calls()


@needs_stock
@needs_toolchain
@EVERY
def test_the_name_shows_the_power_and_no_other_text_changes(tmp_path, which):
    ask = [t for t in [*range(0, 0x1B87, 61), 0xFD, 0xFF, 0x100, 0x223, 0x1B86, 0x1B87, 0x2000, 0x2012, 0x2100, 0x2110, 0x16A] if t != 0xFE]
    texts, others = [], []
    for data in build(which):
        fw = firmware(data)
        fw.kernel()
        fw.poke(0x74133778, 1, 4)
        fw.poke(KEPT, 2, 1)
        others.append([fw.call(0x4007DB98, d0=t, d1=at) for t in ask for at in (0, 1, 5)])
        for kept in (*range(MOST + 2), 255):
            fw.poke(KEPT, kept, 1)
            texts.append([fw.call(0x4007DB98, d0=0xFE, d1=at) for at in range(16)] + [fw.call(0x4007DDD2, d0=0xFE, d1=4)])
        drawn = written(fw)
        fw.run(tmp_path)
        assert 0xFE in [c.a0 & 0xFFFF for c in drawn if c.at == 0x7BC4840B]
    assert [x.d0 & 0xFFFF for x in others[0]] == [x.d0 & 0xFFFF for x in others[1]]
    n = MOST + 3
    old, new = ([[x.d0 & 0xFFFF for x in t] for t in part] for part in (texts[:n], texts[n:]))
    assert all(t == old[0] for t in old) and new[0] == new[-1] == new[-2] == old[0]
    assert ["".join(map(chr, t[:t.index(3)])) for t in new[1:MOST + 1]] == [f"FORCED {p}" for p in flashpower.POWERS.values()]
    assert all(0 < t[-1] <= 200 for t in new[1:MOST + 1])  # pixels wide, of the screen's 360


@needs_stock
@needs_toolchain
def test_the_sign_of_the_dial_stands_before_the_name(tmp_path):
    """Only on FORCED FLASH ON, whatever the power, both together in the middle. Colours: 6 yellow, 2 white."""
    got = {}
    for value, kept in (FORCED, TTL), (FORCED, 5), (AUTO, 5), (SLOW, 5):
        for i, data in enumerate(build()):
            fw = firmware(data)
            fw.kernel()
            calls = written(fw, value, kept)
            widths = [fw.call(0x4007DDD2, d0=text, d1=4) for text in (SIGN, 0xFE)]
            letters = [fw.call(0x4007DB98, d0=SIGN, d1=at) for at in (0, 1)]
            fw.run(tmp_path)
            texts = [(c.a0 & 0xFFFF, c.d0 & 0xFFFF, c.d1 & 0xFFFF, c.a1 & 0xFFFF, c.stack[0], c.stack[1]) for c in calls if c.at == 0x7BC4840B]
            got[value, kept, i] = texts, [w.d0 & 0xFFFF for w in widths], [x.d0 & 0xFFFF for x in letters]
    for value, kept in (AUTO, 5), (SLOW, 5):
        assert got[value, kept, 0][0] == got[value, kept, 1][0]
    for kept in TTL, 5:
        (*before, was), *_ = got[FORCED, kept, 0]
        (*same, sign, name), (sign_width, name_width), letters = got[FORCED, kept, 1]
        assert same == before and letters == [0x1615, 3] and 0 < sign_width < 40
        assert sign[0] == SIGN and sign[4] == 6 and name[0] == was[0] == 0xFE and name[4] == was[4] == 2
        assert sign[2:4] == name[2:4] == was[2:4] and sign[5] == name[5] == was[5]
        assert 3 <= name[1] - sign[1] - sign_width <= 6
        assert abs((sign[1] + name[1] + name_width) / 2 - 180) <= 6 and sign[1] > 0 and name[1] + name_width < 360
