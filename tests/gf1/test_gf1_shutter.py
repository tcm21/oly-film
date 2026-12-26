"""MIN. SHTR SPEED in the GF1's REC menu, for ISO AUTO (lumixfw/minshutter.py, lumixfw/shutter/). Panasonic's own functions meter, open
the menu, store the choice and draw it in the simulator (fwsim.py). On the camera since image 0x40 (GF1 test 23)."""

import math
import struct
from functools import cache

import pytest
from conftest import TOOLCHAIN, needs_toolchain
from fwsim import Firmware
from test_gf1 import STOCK, camera_accepts_checksums, changed_frames, needs_stock, stock
from test_gf1_card import LINE, LINES, LOOKS, OWN, PIXELS, firmware, image, plain

from lumixfw import cardlooks, isomax, minshutter
from lumixfw import patch as gf1

P, A, S, M, IA, SPORT, MY_COLOR = 0x0B, 0x10, 0x11, 0x12, 0x34, 4, 0x44
KEPT = minshutter.KEPT
OFF, ROW, NEXT_ROW = 1, 0x10, 0x20  # the value; the menu's items: ours, and COLOR SPACE below it
REC, ROWS = 0x741216A0, 0x74121980  # the menu's pages, and the rows of its first
STATE = 0x74121A2A


@cache
def looks() -> tuple:
    return tuple(cardlooks.edits(LOOKS, {"nature": "Portra400"}, load=False))


def build(which: str) -> tuple[bytes, bytes]:
    """The image without the menu row and with it: on Panasonic's own, or on one with looks."""
    others = list(looks()) if which == "looks" else []
    return image(others), image(minshutter.merge(others))


# --- the module and the patcher ----------------------------------------------------------------

@needs_toolchain
def test_the_bytes_are_the_compiled_source(tmp_path):
    assert minshutter.compile_code(TOOLCHAIN.tool, tmp_path) == list(minshutter.code())


@needs_stock
def test_where_it_goes_is_blank_or_known():
    old = {0x039463: "7f", 0x039479: "7f", 0x07DB98: "821efaca86", 0x368CD4: "e6e10340", 0x368F08: "aeee0340", 0x375A00: "0c501274",
           0x3780BC: "315e0840", 0x4D26CA: "01", 0x568ED0: "fc83da392874"}
    for at, new in minshutter.edits():
        assert plain()[at:at + len(new)] == (bytes.fromhex(old.pop(at)) if at in old else b"\xff" * len(new))
    assert not old
    assert minshutter.OURS_AT >= cardlooks.LOOKS_AT + 8 + cardlooks.MOST * cardlooks.SIZE  # past any number of looks
    assert plain()[0x3759FC] == ROW and struct.unpack_from("<H", plain(), 0x4D26C8)[0] == ROW
    for copy in 0x7F0000, 0x7F2000:  # the choice: 0 in the settings, in what an update keeps, and not where the picks are
        assert plain()[copy + KEPT - 0x74001CB4] == 0
    assert cardlooks.KEPT[0] + cardlooks.KEPT[1] <= KEPT < 0x74003CAC
    values = [struct.unpack_from("<H", plain(), 0x4D2CD8 + 8 * i)[0] for i in range(10)]
    assert values == [OFF, *minshutter.SPEEDS, 0xFFFF]  # Panasonic's list


@needs_stock
@pytest.mark.parametrize("which", ["alone", "looks"])
def test_it_is_let_in_whole_or_not_at_all(which):
    others = list(looks()) if which == "looks" else []
    edits = minshutter.merge(others)
    raw = gf1.patch(stock(), edits, None)
    assert camera_accepts_checksums(raw) and gf1.deframe(raw)[:gf1.BODY] == image(edits)[:gf1.BODY]
    want = {(at + i) // 32 for at, new in edits for i, v in enumerate(new) if v != plain()[at + i]}
    assert set(changed_frames(raw)) == want | {len(stock()) // 34 - 1}
    assert gf1.patch(stock(), edits[::-1], None) == raw
    ours, rest = minshutter.split(edits)
    assert sorted(ours) == sorted(minshutter.edits(others)) and sorted(rest) == sorted(others)
    mine = {at for at, _ in ours}
    for i, (at, new) in enumerate(edits):
        if at in mine:
            for wrong in [], [(at, new[:-1] + bytes([new[-1] ^ 1]))], [(at + 1, new)]:
                with pytest.raises(gf1.Gf1Error):
                    gf1.patch(stock(), edits[:i] + wrong + edits[i + 1:], None)
    gf1.patch(stock(), edits + gf1.manual_movies() + [gf1.tint("sepia")], None)
    assert any("MIN. SHTR SPEED" in w for w in gf1.warnings(edits)) and not any("MIN. SHTR SPEED" in w for w in gf1.warnings(others))


@needs_stock
def test_a_version_for_looks_is_refused_without_them():
    for wrong in minshutter.edits(list(looks())), [*looks(), *minshutter.edits()]:
        with pytest.raises(gf1.Gf1Error):
            gf1.patch(stock(), wrong, None)


@needs_stock
def test_the_command(tmp_path, capsys):
    out = tmp_path / "GF1__122.bin"
    gf1.main(["patch", "--stock", str(STOCK), "--min-shutter", "--out", str(out)])
    assert out.read_bytes() == gf1.patch(stock(), minshutter.edits())
    assert "MIN. SHTR SPEED" in capsys.readouterr().out


# --- the metering ------------------------------------------------------------------------------

BASE_GAIN = 0x1A8  # ISO 100 in the simulated camera; 168 is a stop
LIGHT = range(0xC00, 0x2FF, -0x80)  # 1/2 stop apart


def meter(fw: Firmware, kept: int, mode: int = P, iso: int = 0, limit: int = 17, f35: int = 24, av: int = 0x39D, flash: int = 0, movie: int = 0) -> list:
    """Shutter, aperture and gain of a photo at each light, 1/256 stop: the camera's code for half press, then for the shot. The lens and
    the light are made up. `limit`: ISO LIMIT SET, 17 is 1600, 21 OFF."""
    out = []
    for light in LIGHT:
        for at, value, size in ((KEPT, kept, 1), (0x74276BC8, mode, 1), (0x74276C24, iso, 1), (0x74276E41, limit, 1), (0x74275FF8, f35, 2), (0x74275FF2, 0, 1),
                                (0x74275D46, av, 2), (0x74275D48, 0x900, 2), (0x74275D4A, av, 2), (0x74275D4C, 0x900, 2), (0x74275D44, 0, 2),
                                (0x74276E92, 0x400, 2), (0x74276E94, 0x700, 2), (0x74276E96, 12, 1), (0x74275FEF, 1, 1), (0x74275E88, 8 * flash, 2),
                                (0x74276E8A, movie, 1), (0x74275AD0, 5 * movie, 1), (0x74276E98, 0, 2), (0x74276BB0, 0, 2), (0x74275D54, light, 2)):
            fw.poke(at, value, size)
        fw.call(0x7BC56C78, d0=4)
        fw.call(0x7BC5DD13)
        fw.call(0x7BC56C78, d0=5)
        fw.call(0x7BC5D9F8)
        out.append([fw.peek(at, 2) for at in (0x74275D5E, 0x74275D66, 0x74275D92)])
    return out


def metered(tmp_path, data: bytes, cases: dict) -> dict:
    fw = Firmware(data, OWN)
    fw.kernel()
    fw.poke(0x74005AB4, BASE_GAIN, 2)
    fw.call(0x7BC591D2)  # the start values
    got = {name: meter(fw, **case) for name, case in cases.items()}
    fw.run(tmp_path, 300)
    return {name: [tuple(x.s16() for x in shot) for shot in shots] for name, shots in got.items()}


def stops(speed: int) -> float:
    """As the camera counts: in thirds of a stop, so 1/125 is 1/128."""
    return 256 * round(3 * math.log2(speed)) / 3


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("which", ["alone", "looks"])
def test_each_speed_holds_until_the_iso_limit(tmp_path, which):
    before, after = build(which)
    modes = {"P": {"mode": P}, "A": {"mode": A}}
    old = metered(tmp_path, before, {m: {"kept": 0, **kw} for m, kw in modes.items()})
    new = metered(tmp_path, after, {(m, v): {"kept": v, **kw} for m, kw in modes.items() for v in minshutter.SPEEDS})
    for (mode, value), shots in new.items():
        want, held = stops(minshutter.SPEEDS[value]), 0
        for (tv, av, gain), (old_tv, old_av, old_gain) in zip(shots, old[mode]):
            assert av == old_av and abs((tv - gain * 256 / 168) - (old_tv - old_gain * 256 / 168)) <= 4  # as bright as before
            if tv < want - 4:  # slower than asked: only at the limit
                assert gain >= BASE_GAIN + 4 * 168 - 4
            elif gain > BASE_GAIN + 4:
                assert abs(tv - want) <= 4
                held += 1
        assert held >= 4


@needs_stock
@needs_toolchain
def test_everything_else_meters_as_before(tmp_path):
    before, after = build("looks")
    set_to = 6  # 1/125
    others = {f"mode {m:#x}, iso {iso}": {"mode": m, "iso": iso} for m in (S, M, IA, SPORT, MY_COLOR, 3, 0x47) for iso in (0, 1)}
    others |= {"ISO 200": {"iso": 8}, "ISO 200 in A": {"iso": 8, "mode": A}, "flash": {"flash": 1}, "flash in A": {"flash": 1, "mode": A},
               "movie": {"movie": 1}, "movie in A": {"movie": 1, "mode": A}}
    old = metered(tmp_path, before, {n: {"kept": set_to, **kw} for n, kw in others.items()})
    assert metered(tmp_path, after, {n: {"kept": set_to, **kw} for n, kw in others.items()}) == old


@needs_stock
@needs_toolchain
def test_off_and_a_spoilt_choice_are_panasonics(tmp_path):
    before, after = build("alone")
    cases = {(kept, f35): {"kept": kept, "f35": f35} for kept in (0, 1, 2, 11, 0x83, 255) for f35 in (24, 200)}
    assert metered(tmp_path, after, cases) == metered(tmp_path, before, cases)


@needs_stock
@needs_toolchain
def test_a_long_lens_keeps_its_faster_rule(tmp_path):
    before, after = build("alone")
    old = metered(tmp_path, before, {"": {"kept": 0, "f35": 400}})[""]
    new = metered(tmp_path, after, {v: {"kept": v, "f35": 400} for v in (3, 9)})  # 1/60 and 1/250: stock takes 1/284
    assert new[3] == new[9] == old


# --- ISO LIMIT SET at OFF (lumixfw/isomax.py) ------------------------------------------------------

NO_LIMIT, ISO_3200 = 21, 20


def with_iso_max() -> tuple[bytes, bytes]:
    """The image with looks and the menu row, without the change and with it."""
    edits = minshutter.merge(list(looks()))
    return image(edits), image(edits + isomax.edits())


@needs_toolchain
def test_the_iso_max_bytes_are_the_compiled_source(tmp_path):
    assert isomax.compile_code(TOOLCHAIN.tool, tmp_path) == isomax.edits()


@needs_stock
def test_iso_max_is_let_in_whole_or_not_at_all(tmp_path, capsys):
    edits, blank = isomax.edits(), 0
    for at, new in edits:
        old = plain()[at:at + len(new)]
        blank += old == b"\xff" * len(new)
        assert old in (bytes.fromhex("fca8416e2774"), b"\xff" * len(new))
    assert len(edits) == 4 and blank == 1
    assert isomax.OURS_AT >= max(at + len(new) for at, new in minshutter.edits() if at < 0x510000)
    for i, (at, new) in enumerate(edits):
        for wrong in [], [(at, new[:-1] + bytes([new[-1] ^ 1]))]:
            with pytest.raises(gf1.Gf1Error):
                gf1.patch(stock(), edits[:i] + wrong + edits[i + 1:], None)
    out = tmp_path / "GF1__122.bin"
    gf1.main(["patch", "--stock", str(STOCK), "--min-shutter", "--iso-max", "--out", str(out)])
    assert out.read_bytes() == gf1.patch(stock(), minshutter.edits() + edits)
    assert "ISO LIMIT SET at OFF" in capsys.readouterr().out


@needs_stock
@needs_toolchain
def test_off_meters_as_a_limit_of_3200(tmp_path):
    before, after = with_iso_max()
    cases = {(mode, iso, kept): {"mode": mode, "iso": iso, "kept": kept} for mode in (P, A, S) for iso in (0, 1) for kept in (0, 6)}
    want = metered(tmp_path, before, {n: {**kw, "limit": ISO_3200} for n, kw in cases.items()})
    old = metered(tmp_path, before, {n: {**kw, "limit": NO_LIMIT} for n, kw in cases.items()})
    got = metered(tmp_path, after, {n: {**kw, "limit": NO_LIMIT} for n, kw in cases.items()})
    assert got == want
    for name, shots in got.items():
        if name[:2] == (S, 1):  # INTELLIGENT ISO does nothing in S: ISO 100 whatever the limit
            continue
        assert max(gain for *_, gain in shots) == pytest.approx(BASE_GAIN + 5 * 168, abs=4)  # ISO 3200
        assert max(gain for *_, gain in old[name]) <= BASE_GAIN + 3 * 168  # Panasonic's 400, 800 with INTELLIGENT ISO


@needs_stock
@needs_toolchain
def test_iso_max_changes_nothing_else(tmp_path):
    before, after = with_iso_max()
    modes = [m for m in range(0x49) if m not in (P, A, S)]
    cases = {f"mode {m:#x}, iso {iso}": {"mode": m, "iso": iso, "limit": NO_LIMIT} for m in modes for iso in (0, 1)}
    cases |= {f"limit {n} in {m:#x}": {"mode": m, "limit": n} for n in (8, 11, 14, 17) for m in (P, A, S)}
    for m in (P, A, S):
        cases |= {f"ISO 400 in {m:#x}": {"mode": m, "iso": 11, "limit": NO_LIMIT}, f"flash in {m:#x}": {"mode": m, "flash": 1, "limit": NO_LIMIT},
                  f"movie in {m:#x}": {"mode": m, "movie": 1, "limit": NO_LIMIT}}
    cases = {n: {"kept": 0, **kw} for n, kw in cases.items()}
    assert metered(tmp_path, after, cases) == metered(tmp_path, before, cases)


# --- the menu ----------------------------------------------------------------------------------

def menu(fw: Firmware, kept: int, mode: int, row: int, level: int = 1, value: int = 0) -> None:
    """The REC menu with the cursor on this row; level 2: its list is open at `value`."""
    for at, v, size in (KEPT, kept, 1), (0x7412E7F4, mode, 1), (0x74133424, REC, 4):
        fw.poke(at, v, size)
    fw.call(0x4003C1B7)  # the camera's rules for the rows
    for at, v, size in (0x7412F888, 0, 2), (0x7412F88A, row, 2), (0x7412F88C, value, 2), (0x7412F88E, level, 1), (0x7412F890, ROWS, 4):
        fw.poke(at, v, size)


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("which", ["alone", "looks"])
def test_the_row_opens_moves_and_stores(tmp_path, which):
    fw, up, down, press, take = firmware(build(which)[1]), 0x4003BE8B, 0x4003BDA2, 0x4003E881, 0x4003F742
    fw.kernel()

    def now():
        return [fw.peek(at, size) for at, size in ((0x7412F88E, 1), (0x7412F88A, 2), (0x7412F88C, 2), (KEPT, 1))]
    menu(fw, 0, P, NEXT_ROW)
    fw.call(up)
    seen = [now()]
    fw.call(press)
    seen.append(now())
    walk = []
    for _ in range(9):
        fw.call(down)
        walk.append(fw.peek(0x7412F88C, 2))
    for value in minshutter.SPEEDS:
        fw.poke(0x7412F88C, value, 2)
        fw.call(take)
        kept = now()
        menu(fw, value, P, ROW)
        fw.call(press)
        seen.append((value, kept, now()))
    fw.poke(0x7412F88C, OFF, 2)
    fw.call(take)
    off = fw.peek(KEPT, 1)
    spoilt = []
    for bad in 2, 11, 0x86, 255:
        menu(fw, bad, P, ROW)
        fw.call(press)
        spoilt.append(fw.peek(0x7412F88C, 2))
    fw.run(tmp_path, 100)
    on_row, opened, *stored = seen
    assert (on_row[0].u8(), on_row[1].s16()) == (1, ROW)
    assert (opened[0].u8(), opened[1].s16(), opened[2].s16(), opened[3].u8()) == (2, ROW, OFF, 0)
    assert [x.s16() for x in walk] == [*minshutter.SPEEDS, max(minshutter.SPEEDS)]  # the list ends there
    for value, kept, again in stored:
        assert kept[3].u8() == value and (again[0].u8(), again[2].s16()) == (2, value)
    assert off.u8() == OFF and {x.s16() for x in spoilt} == {OFF}


@needs_stock
@needs_toolchain
def test_the_row_is_grey_where_iso_limit_is(tmp_path):
    fw, got = firmware(build("alone")[1]), {}
    fw.kernel()
    for mode in range(0x49):
        menu(fw, 0, mode, ROW)
        got[mode] = fw.peek(STATE, 1), fw.peek(0x741219EA, 1)  # ours, ISO LIMIT SET's
    fw.run(tmp_path, 100)
    assert {m: ours.u8() for m, (ours, _) in got.items()} == {m: 3 if m in (P, A, S) else 2 for m in got}
    assert all(ours.u8() == limit.u8() for ours, limit in got.values())


def drawn(tmp_path, data: bytes, cases) -> list[bytes]:
    """The menu as the camera's own code draws it: (row, level, value, kept, shooting mode, language). The drawing task gets its copy of
    the menu's state the camera's way."""
    fw, got = firmware(data), []
    fw.kernel()
    fw.call(0x400A195B)
    for row, level, value, kept, mode, language in cases:
        for at, v, size in ((0x741211AC, 0x1002, 2), (0x741310D0, 1, 1), (0x74121150, 0, 1), (0x7412114C, 0, 4), (0x74121148, 0, 4), (0x741310DC, 0, 1),
                            (0x74133778, language, 4), (0x7412AE44, 0, 4), (0x7412AE54, 0, 1)):
            fw.poke(at, v, size)
        menu(fw, kept, mode, row, level, value)
        fw.call(0x40019331)
        fw.call(0x7BC4579C, a0=0x74134544, a1=0x7412FB6C, d0=0x1564)
        fw.poke(PIXELS, bytes(LINE * LINES))
        fw.call(0x4007CEAD, d0=1)
        fw.call(0x40082F2A, d0=2)
        fw.call(0x4008394D, d0=1)  # everything new
        fw.call(0x40071957)
        fw.calls()
        got.append(fw.peek(PIXELS, LINE * LINES))
    fw.run(tmp_path, 100)
    return [g.raw for g in got]


@needs_stock
@needs_toolchain
def test_the_row_and_its_list_are_drawn(tmp_path):
    data = build("looks")[1]
    rows = drawn(tmp_path, data, [(ROW, 1, 0, kept, P, 1) for kept in (0, *minshutter.SPEEDS)] + [(ROW, 1, 0, 255, P, 1), (ROW, 1, 0, 6, SPORT, 1)])
    assert len(set(rows[:9])) == 9 and rows[9] == rows[0] and rows[10] not in rows[:9]  # a value each; a spoilt one is OFF; grey
    lists = drawn(tmp_path, data, [(ROW, 2, value, 6, P, 1) for value in (OFF, *minshutter.SPEEDS)])
    assert len(set(lists)) == 9


@needs_stock
@needs_toolchain
def test_the_other_rows_are_drawn_as_before(tmp_path):
    before, after = build("looks")
    cases = [(row, 1, 0, 0, P, language) for row in (17, 9, 13, 36, 8, 27) for language in (0, 1)] + [(41, 2, 0, 0, P, 1)]
    assert drawn(tmp_path, before, cases) == drawn(tmp_path, after, cases)


@needs_stock
@needs_toolchain
def test_the_texts(tmp_path):
    """Our texts, the room for the value beside the row's name in every language, and some of everybody else's, the looks' names too."""
    ask = [*range(0, 0x1B87, 61), 0x1B86, 0x1B87, 0x1FFF, 0x2000, 0x2012, 0x20FF, 0x2110, 0x16A]
    results = []
    for which in "alone", "looks":
        before, after = map(firmware, build(which))
        others = [[fw.call(0x4007DB98, d0=text, d1=at) for text in ask for at in (0, 1, 5)] for fw in (before, after)
                  if fw.poke(0x74133778, 1, 4) is None]
        ours = [[after.call(0x4007DB98, d0=0x2100 + n, d1=at) for at in range(7)] for n in range(16)]
        widths = []
        for language in range(24):
            after.poke(0x74133778, language, 4)
            widths.append([after.call(0x4007DDD2, d0=text, d1=4) for text in (0x1F6, *range(0x2108, 0x2110))])
        before.run(tmp_path)
        after.run(tmp_path)
        assert [x.d0 & 0xFFFF for x in others[0]] == [x.d0 & 0xFFFF for x in others[1]]
        speeds = [str(v) for v in minshutter.SPEEDS.values()]
        letters = [[x.d0 & 0xFFFF for x in text] for text in ours]
        assert ["".join(map(chr, text[:text.index(3)])) for text in letters] == ["1/" + v for v in speeds] + speeds
        for name, *values in widths:
            assert (name.d0 & 0xFFFF) + max(v.d0 & 0xFFFF for v in values) <= 224  # pixels from the name to the right edge, 230
        results.append(others)
    assert [x.d0 for x in results[0][0]] != [x.d0 for x in results[1][0]]  # the looks' names were in it
