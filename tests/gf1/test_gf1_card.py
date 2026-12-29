"""Looks in the GF1's image, picked with the dial, and their names on the screen (lumixfw/cardlooks.py, lumixfw/card/).
Panasonic's own functions run in the simulator (fwsim.py) with the new code in the image, and a pretend card. Not on a camera yet."""

import struct
from dataclasses import replace
from functools import cache
from pathlib import Path

import pytest
from conftest import SIM, TOOLCHAIN, needs_toolchain, run_tool, stock_image
from fwsim import FLASH, PARTS, RAM, Firmware
from test_gf1 import camera_accepts_checksums, changed_frames, needs_stock, stock

from lumixfw import cardlooks as card
from lumixfw import patch as gf1

SETTINGS, BLOCK = 0x74276E30, 0x74276BC8  # picture settings; what the picture functions take from them
OWN = 0x7BD91300, 0x7BD9B900
USED = 0x0B, 0x10, 0x11, 0x12, 0x0D, 0x47, 0x48  # P, A, S, M, movies
OTHERS = 1, 2, 3, 4, 6, 8, 0x1B, 0x21, 0x30, 0x34, 0x35, 0x44  # scene modes, iA, My Color
SLOTS = {"dynamic": "TealOrange", "nature": "Portra400", "nostalgic": "Bleach", "vibrant": "Velvia", "dynamic-bw": "TriX", "smooth-bw": "HP5"}
TEXTS = dict(zip(card.MODES, (0x168, 0x169, 0x16A, 0x16B, 0x171, 0x172, 0x16C, 0x16D, 0x16E)))


# --- made looks: no numpy, no fitting ----------------------------------------------------------

def made(name: str, label: str = "", bw: bool = False, seed: int = 1, **more) -> card.CardLook:
    def data(n, k):
        return bytes((seed * 31 + k + 7 * i) & 0xFF for i in range(n))
    return card.CardLook(name, label or name, bw, data(350, 1), bytes(160) if bw else data(160, 2), bytes(240) if bw else data(240, 3),
                         **{"gain": (128, 128) if bw else (130 + seed % 30, 120 - seed % 30), "level": (0, 0) if bw else (seed % 30, -(seed % 30)), "sign": bw, **more})


LOOKS = [made(n, n, n in ("TriX", "HP5", "Ortho"), i + 1)
         for i, n in enumerate(["Portra400", "Gold200", "Velvia", "TealOrange", "Bleach", "TriX", "HP5", "Ortho"])]
OF = {x.id: x for x in LOOKS}


@cache
def plain() -> bytes:
    return gf1.deframe(stock())


def image(edits, base: bytes = b"") -> bytes:
    data = bytearray(base or plain())
    for at, new in edits:
        data[at:at + len(new)] = new
    return bytes(data)


# --- the module and the patcher ----------------------------------------------------------------

@needs_toolchain
def test_the_bytes_are_the_compiled_source(tmp_path):
    assert card.compile_code(TOOLCHAIN.tool, tmp_path) == list(card.code())


def test_a_look_packs_and_reads_back():
    for look in LOOKS:
        raw = look.pack()
        assert len(raw) == card.SIZE and card.unpack(raw) == look


@needs_stock
def test_where_it_goes_is_blank_or_known():
    old = {0x00199C: "cdb008c010", 0x07DB98: "821efaca86", 0x566DD7: "fca84e6e2774", 0x58A03D: "f8bc105c08", 0x58C954: "f8411ea004",
           0x59623A: "cd2601f014", 0x5B892E: "f89304f893", 0x36B338: "52b10440", 0x36B340: "59b10440", 0x062CEC: "dd1f57be3b"}
    for at, new in card.edits(LOOKS):
        if at in old:
            assert plain()[at:at + len(new)].hex() == old.pop(at)
        else:
            assert set(plain()[at:at + max(len(new), card.STATE_ROOM)]) == {0xFF}
    assert not old
    assert struct.unpack_from("<I", plain(), 0x36B334)[0] == 16 and struct.unpack_from("<I", plain(), 0x36B33C)[0] == 17  # key codes 15, 16
    for copy in 0x7F0000, 0x7F2000:  # what is kept: free in the settings, and in what an update keeps
        assert not any(plain()[copy + card.KEPT[0] - 0x74001CB4:][:card.KEPT[1]])
    assert 0x1E00 <= card.KEPT[0] - 0x74001CB4 < 0x1FF8 - card.KEPT[1]
    assert 8 + card.MOST * card.SIZE + card.LOOKS_AT <= 0x510000 and 0x7BD91400 + card.MOST * card.SIZE <= OWN[1]
    assert set(plain()[OWN[0] - RAM:OWN[1] - RAM]) == {0xFF}


@needs_stock
def test_it_is_let_in_whole_or_not_at_all():
    trial = card.edits(LOOKS, SLOTS | {"standard-bw": "Ortho"}, load=False)
    for edits in card.edits(LOOKS), trial:
        raw = gf1.patch(stock(), edits, None)
        assert camera_accepts_checksums(raw) and gf1.deframe(raw)[:gf1.BODY] == image(edits)[:gf1.BODY]
        want = {(at + i) // 32 for at, new in edits for i, v in enumerate(new) if v != plain()[at + i]}
        assert set(changed_frames(raw)) == want | {len(stock()) // 34 - 1}
        assert card.read(gf1.deframe(raw)) == LOOKS
        for i, (at, new) in enumerate(edits):
            if edits is trial or at != card.LOAD_AT:
                for wrong in [], [(at, new[:-1] + bytes([new[-1] ^ 1]))], [(at + 1, new)]:
                    with pytest.raises(gf1.Gf1Error):
                        gf1.patch(stock(), edits[:i] + wrong + edits[i + 1:], None)
        for more in [gf1.gains({"nature": (10, 0)})], gf1.levels({"nature": (1, 1)}), gf1.exposure(["vibrant"]), [(0x7FA000, b"\x12\x34")]:
            with pytest.raises(gf1.Gf1Error):
                gf1.patch(stock(), edits + more, None)
        gf1.patch(stock(), edits + gf1.manual_movies() + [gf1.tint("sepia")], None)
        assert any("changes code (looks and their names" in w for w in gf1.warnings(edits))


@pytest.mark.parametrize("bad", [
    lambda: card.edits([]), lambda: card.edits(LOOKS + [LOOKS[0]]), lambda: card.edits(LOOKS, {"nature": "TriX"}, False),
    lambda: card.edits(LOOKS, {"dynamic-bw": "Velvia"}, False), lambda: card.edits(LOOKS, {"nature": "No"}, False), lambda: card.settings(["A", "A"]),
    lambda: made("Off").pack(), lambda: made("a b").pack(), lambda: made("x" * 15).pack(), lambda: made("a", "a|b").pack(),
    lambda: made("a", gain=(63, 128)).pack(), lambda: made("a", level=(0, 33)).pack(),
    lambda: card.generate(LOOKS, [("TriX", made("Mine"))]), lambda: card.generate(LOOKS, [("Gold200", made("Velvia"))]),
    lambda: card.generate(LOOKS, [("No", made("Mine"))]), lambda: card.generate(LOOKS, [("Gold200", made("A")), ("Gold200", made("B"))])])
def test_what_makes_no_sense_is_refused(bad):
    with pytest.raises(card.CardError):
        bad()


def test_the_settings_file_keeps_the_other_cameras_lines():
    assert card.settings(["Velvia", "TriX"]).splitlines()[1:] == ["gf1look.menu1=Velvia", "gf1look.menu2=TriX", "gf1look.name=on"]
    other = "All cameras\r\nfilmlook.slot1=Gold200\r\ngf1look.menu7=Velvia\r\nxzlook.vivid=TealOrange\r\n"
    new = card.settings(["TriX"], False, other)
    assert new == "All cameras\r\nfilmlook.slot1=Gold200\r\nxzlook.vivid=TealOrange\r\ngf1look.menu1=TriX\r\ngf1look.name=off\r\n"
    assert card.settings(["TriX"], False, new) == new


# --- the camera's functions --------------------------------------------------------------------

def firmware(data: bytes) -> Firmware:
    fw = Firmware(data, OWN)
    fw.poke(0x7428749C, SETTINGS, 4)
    fw.poke(0x742874A0, BLOCK, 4)
    fw.frames = {**fw.frames, **dict.fromkeys((0x4000199C, 0x7BC56D71, 0x7BC7C94E), (0, 8))}  # entered halfway: with room at (sp), as there
    return fw


def choose(fw: Firmware, film: int, shooting: int, contrast: int = 2) -> None:
    fw.poke(SETTINGS, bytes(0x60))
    fw.poke(SETTINGS + 0x1A, bytes([contrast, 2, 2, 2, film]))
    fw.poke(BLOCK, bytes([shooting]) + bytes(0x3F))


def content(data: bytes, block) -> tuple[bytes, ...]:
    """What the five pointers of the settings block show: curve, colour, colour, hue, hue."""
    out = []
    for at, size in (0x08, 70), (0x14, 16), (0x18, 16), (0x24, 24), (0x28, 24):
        where = block.u32(at)
        if 0xBBC00000 <= where < 0xBC000000:
            where -= 0x40000000
        for _, base, spans in PARTS:
            for a, b in spans:
                if base <= where < base + b - a:
                    out.append(data[a + where - base:][:size])
                base += b - a
    assert len(out) == 5
    return tuple(out)


def look_content(look: card.CardLook, contrast: int, stock_content: tuple[bytes, ...]) -> tuple[bytes, ...]:
    curve = look.curves[70 * contrast:][:70]
    if look.bw:
        return curve, *stock_content[1:]
    return (curve, *(look.colour[32 * contrast + 16 * n:][:16] for n in (0, 1)), *(look.hue[48 * contrast + 24 * n:][:24] for n in (0, 1)))


CASES = [(film, shooting, contrast) for film in range(9) for shooting in (*USED, *OTHERS) for contrast in (range(5) if shooting in USED[:1] else (2,))]


def pictures(tmp_path, data: bytes) -> list[tuple]:
    """Tables, gains of a photo and of live view, black levels, exposure step and Nostalgic's warmth, for every case."""
    # two pieces out of the middle of long functions: they end early here
    data = image([(0x7BC56DFF - RAM, bytes.fromhex("df0008")), (0x7BC7C9B3 - RAM, bytes.fromhex("f8bc2adf0008"))], data)
    fw, got = firmware(data), []
    for film, shooting, contrast in CASES:
        choose(fw, film, shooting, contrast)
        fw.call(0x7BC860F4, a0=SETTINGS, a1=BLOCK)
        block = fw.peek(BLOCK, 0x40)
        choose(fw, film, shooting, contrast)
        gains = []
        for photo in 1, 0:
            fw.poke(0x74400000, struct.pack("<2H", 500, 370))
            fw.call(0x7BC79F4E, a0=0x74400000, a1=0x74400002, d0=photo)
            gains.append(fw.peek(0x74400000, 4))
        fw.poke(0x74400100, bytes(0x24))
        fw.poke(0x7440011C, 0x200, 2)
        fw.call(0x7BCA8912, a0=0x74400100)
        levels = fw.peek(0x9C001840, 8)
        fw.call(0x7BC56D71)
        exposure = fw.peek(0x74283962, 1)
        warmth = fw.call(0x7BC7C94E, stack=(0,) * 7 + (1000 | 1000 << 16,))
        got.append((block, *gains, levels, exposure, warmth))
    fw.run(tmp_path, 120)
    return [(content(data, b), g.raw, v.raw, n.raw, e.raw, w.d0 if film == 4 else None) for (film, *_), (b, g, v, n, e, w) in zip(CASES, got)]


@needs_stock
@needs_toolchain
def test_every_slot_in_every_shooting_mode(tmp_path):
    """A look goes where it should, whole, and nowhere else."""
    slots = {m: LOOKS[k].id for m, k in zip(card.MODES, (0, 3, 1, 2, 4, 2, 7, 5, 6))}
    for d in "ab":
        (tmp_path / d).mkdir()
    before = pictures(tmp_path / "a", plain())
    after = pictures(tmp_path / "b", image(card.edits(LOOKS, slots, load=False)))
    for (film, shooting, contrast), old, new in zip(CASES, before, after):
        if shooting in OTHERS:
            assert new == old, (film, shooting)
            continue
        look = OF[slots[card.MODES[film]]]
        assert new[0] == look_content(look, contrast, old[0]), (film, shooting, contrast)
        for a, b in (old[1], new[1]), (old[2], new[2]):
            assert struct.unpack("<2H", b) == pytest.approx([v * g / 128 for v, g in zip(struct.unpack("<2H", a), look.gain)], abs=1.6)
        assert struct.unpack("<4H", new[3]) == (0x200, 0x200 + look.level[1], 0x200 + look.level[0], 0x200)
        assert new[4] == b"\x0c" and new[5] in (None, 1000)
    # Panasonic's own shifts are there to be taken out
    assert {old[4] for (_, shooting, _), old in zip(CASES, before) if shooting in USED} == {b"\x0c", b"\x0b", b"\x0d", b"\x09"}
    assert {old[5] for (film, shooting, _), old in zip(CASES, before) if film == 4 and shooting in USED} == {900}


@needs_stock
@needs_toolchain
def test_off_is_panasonics(tmp_path):
    for d in "ab":
        (tmp_path / d).mkdir()
    assert pictures(tmp_path / "a", image(card.edits(LOOKS))) == pictures(tmp_path / "b", plain())


@needs_stock
@needs_toolchain
def test_the_same_picture_as_the_image_made_from_the_slots(tmp_path):
    """The real looks, against the way of image 0x3C, which is right on the camera."""
    pytest.importorskip("scipy")
    from looklab import camera, gf1slots
    from looklab import gf1 as tone

    def drawn(got):
        """The curve as what it does: Smooth B&W keeps the same one in another form, with flat pieces past the end."""
        curve = tone.decode(got[0][0])
        return tuple(curve.at(range(16385))), got[0][1:], got[1:]

    maker = gf1slots.Maker(camera.Camera.from_stock(stock_image()), stock(), own=tmp_path)
    old = gf1slots.Slots({**dict.fromkeys(gf1slots.NAMES, ""), **SLOTS}, 0x3C, True)
    table = tmp_path / "e.txt"
    table.write_text(maker.edits(old.picks, "", True), encoding="utf-8")
    for d in "ab":
        (tmp_path / d).mkdir()
    before = pictures(tmp_path / "a", image(gf1.read_edits(table)))
    after = pictures(tmp_path / "b", image(maker.card_edits(replace(old, card="trial"))))
    for case, a, b in zip(CASES, before, after):
        if case[1] in USED:
            assert a == b or drawn(a) == drawn(b), case


# --- texts -------------------------------------------------------------------------------------

BLOB = 0x404F8000


@cache
def blob(work: str) -> bytes:
    tool, src, at = TOOLCHAIN.tool, SIM / "gf1card", Path(work)
    run_tool([tool("as"), "-o", str(at / "s.o"), str(src / "fake.S")])
    run_tool([tool("gcc"), "-Os", "-ffreestanding", "-fno-common", "-fno-builtin", "-fno-tree-loop-distribute-patterns", "-c", str(src / "fake.c"), "-o", str(at / "c.o")])
    run_tool([tool("ld"), f"-Ttext={BLOB:#x}", "-Tbss=0x744f0000", "--defsym", "new_place=0x4007db98", "--defsym", "old_place=0x404f7f00", "-e", f"{BLOB:#x}", "--no-warn-rwx-segments", "-o", str(at / "f.elf"), str(at / "s.o"), str(at / "c.o")])
    run_tool([tool("objcopy"), "-O", "binary", "-R", ".bss", str(at / "f.elf"), str(at / "f.bin")])
    raw = (at / "f.bin").read_bytes()
    assert len(raw) < 0x1000
    return raw


def faked(work, data: bytes, cfg: bytes = b"", lkg: bytes = b"") -> bytes:
    """`data` with the pretend card in blank flash, and these files on it."""
    assert len(cfg) < 0x1FFC and len(lkg) < 0x510000 - 0x4FB004
    jumps = [(at - RAM, b"\xdc" + struct.pack("<i", BLOB + 16 * n - at)) for n, at in enumerate((0x7BC46F9E, 0x7BC4704F, 0x7BC47033))]
    return image([(BLOB - FLASH, blob(str(work))), *jumps, (0x4F9000, struct.pack("<I", len(cfg)) + cfg), (0x4FB000, struct.pack("<I", len(lkg)) + lkg),
                  (0x4F7F00, plain()[0x7DB98:0x7DBBD])], data)


@pytest.fixture(scope="module")
def work(tmp_path_factory):
    return tmp_path_factory.mktemp("fake")


def name_calls(fw: Firmware, mode: str, language: int = 1) -> list:
    fw.poke(0x74133778, language, 4)
    return [fw.call(0x4007DB98, d0=TEXTS[mode], d1=i) for i in range(18)]


def shown(calls: list) -> str:
    return "".join(chr(c.d0) for c in calls).partition("\3")[0]


@needs_stock
@needs_toolchain
def test_names_on_the_screen(tmp_path):
    slots = {"nature": "Portra400", "smooth-bw": "HP5", "standard-bw": "Ortho"}
    looks = [replace(x, label={"Portra400": "Portra 400", "HP5": "HP5 Plus"}.get(x.id, x.label), sign=x.bw and x.id != "Ortho") for x in LOOKS]
    fw = Firmware(image(card.edits(looks, slots, load=False)), OWN)
    got = {(m, k): name_calls(fw, m, k) for m in card.MODES for k in (1, 5)}
    fw.run(tmp_path)
    english = {m: shown(got[m, 1]) for m in card.MODES}
    assert english == {"standard": "STANDARD", "dynamic": "DYNAMIC", "nature": "Portra 400", "smooth": "SMOOTH", "nostalgic": "NOSTALGIC",
                       "vibrant": "VIBRANT", "standard-bw": "Ortho", "dynamic-bw": "DYNAMIC\u0f1c", "smooth-bw": "HP5 Plus\u0f1c"}
    assert shown(got["nature", 5]) == "Portra 400" and shown(got["dynamic", 5]) != "Portra 400"


@needs_stock
@needs_toolchain
def test_every_other_text_is_panasonics(tmp_path, work):
    fw = Firmware(faked(work, image(card.edits(LOOKS, SLOTS, load=False))), OWN)
    got = fw.call(BLOB + 48)
    fw.run(tmp_path, 300)
    assert got.d0 == 0


# --- the screen of the FILM MODE button --------------------------------------------------------

PIXELS, LINE, LINES = 0xB464D000, 384, 240
TITLE = 0xB47C8B00  # a second layer of the same size, with the title line
YELLOW, WHITE, PANEL = 6, 2, 0x81


def drawn(tmp_path, data: bytes, cases, values: bytes = bytes(4), layers=(PIXELS,)) -> list[bytes]:
    """The screen as the camera's own code draws it, a byte a pixel: (screen, film mode, row, shooting mode, language). `values`:
    contrast, sharpness, saturation and noise reduction, 0 to 4 for -2 to +2. More than one of `layers` come one after another. Only the menu's
    own variables are set here. The copies that the drawing works from are the camera's, or a wrong address in our code would be
    tested with the same wrong address (image 0x3E, GF1 test 21)."""
    fw, got = firmware(data), []
    fw.kernel()
    fw.call(0x400A195B)  # where the drawing task has its copy of the menu's state
    for screen, film, row, shooting, language in cases:
        for at, value, size in ((0x7412E7F4, shooting, 1), (0x7412E820, film, 1), (0x7412E821, values, 0), (0x741211AC, screen, 2), (0x7412F88A, row, 2), (0x7412F890, 0x74122750, 4),
                                (0x741310D0, 1, 1), (0x74121150, 0, 1), (0x7412114C, 0, 4), (0x74121148, 0, 4), (0x741310DC, 0, 1),
                                (0x74133778, language, 4), (0x7412AE44, 0, 4), (0x7412AE54, 0, 1)):
            fw.poke(at, value, size)
        fw.call(0x40019331)  # the menu's task: copies its state and sends the copy
        fw.call(0x7BC4579C, a0=0x74134544, a1=0x7412FB6C, d0=0x1564)  # the drawing task takes it (FUN_400a1720)
        for layer in layers:
            fw.poke(layer, bytes(LINE * LINES))
        fw.call(0x4007CEAD, d0=1)  # the sizes of the camera's own screen
        fw.call(0x40062862 if screen == 0x1005 else 0x40063470)
        fw.calls()
        got.append([fw.peek(layer, LINE * LINES) for layer in layers])
    fw.run(tmp_path, 100)
    return [b"".join(g.raw for g in one) for one in got]


def panel(old: bytes, new: bytes) -> tuple[int, int, int, int, set] | None:
    """Where the new picture differs, and in which colours. It must have been empty there."""
    at = [i for i, (a, b) in enumerate(zip(old, new)) if a != b]
    assert all(old[i] == 0 for i in at)
    if not at:
        return None
    x, y = [i % LINE for i in at], [i // LINE for i in at]
    return min(x), min(y), max(x), max(y), {new[i] for i in at}


WIDE = [replace(x, label={"Portra400": "Kodachrome 64", "TriX": "Tri-X 400"}.get(x.id, x.label)) for x in LOOKS]


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("part", range(4))
def test_the_look_beside_the_film_mode_in_every_language(tmp_path, part):
    """Only on empty screen, inside it, and all else is Panasonic's: also the film mode's own name in the box."""
    cases = [(0x1005, film, row, 0x0B, language) for language in range(part, 23, 4) for film in range(9) for row in (0, 1)]
    for d in "ab":
        (tmp_path / d).mkdir()
    full = {m: "TriX" if m.endswith("-bw") else "Portra400" for m in card.MODES}
    before, after = drawn(tmp_path / "a", plain(), cases), drawn(tmp_path / "b", image(card.edits(WIDE, full, load=False)), cases)
    for case, old, new in zip(cases, before, after):
        left, top, right, bottom, colours = panel(old, new)
        assert right == 355 and (top, bottom) in ((36, 61), (70, 95)), (case, left, top, right, bottom)
        assert colours == ({YELLOW, WHITE, PANEL} if case[2] == 0 else {WHITE, PANEL}), case
        if case[4] == 0:
            assert top == 36  # Japanese, the author's camera: always on the line of the film mode


@needs_stock
@needs_toolchain
def test_where_the_look_does_not_belong_the_screen_is_panasonics(tmp_path):
    """MULTI FILM and My Film, scene modes, My Color; and the page that explains the film mode shows the look without the dial."""
    cases = [(0x1005, film, 0, shooting, 0) for film, shooting in ((9, 0x0B), (10, 0x0B), (11, 0x0B), (2, 0x04), (2, 0x44))] + [(0x1006, 2, 0, 0x0B, 0)]
    for d in "ab":
        (tmp_path / d).mkdir()
    before, after = drawn(tmp_path / "a", plain(), cases), drawn(tmp_path / "b", image(card.edits(LOOKS, SLOTS, load=False)), cases)
    assert before[:5] == after[:5]
    assert panel(before[5], after[5])[4] == {WHITE, PANEL}


@needs_stock
@needs_toolchain
def test_the_name_drawn_is_the_looks(tmp_path):
    """The letters of the panel are those of the camera's font; without a look it says Original."""
    def letters(text, line):
        out = bytearray()
        for c in text:
            at = struct.unpack_from("<I", plain(), card.FONT + 4 * ord(c))[0] - FLASH
            wide = plain()[at + 1]
            row = plain()[at + 5 + line * ((wide + 7) // 8):]
            out += bytes(row[i // 8] >> (7 - i % 8) & 1 for i in range(wide))
        return bytes(out)
    looks = [replace(x, label="Portra 400") if x.id == "Portra400" else x for x in LOOKS]
    got = drawn(tmp_path, image(card.edits(looks, {"nature": "Portra400"}, load=False)), [(0x1005, 2, 0, 0x0B, 0), (0x1005, 3, 0, 0x0B, 0)])
    for raw, text in zip(got, ("Portra 400", "Original")):
        size = card.width(plain(), text)
        for line in range(24):
            at = (36 + 1 + line) * LINE + 351 - size
            assert bytes(v == WHITE for v in raw[at:at + size]) == letters(text, line)


@needs_stock
@needs_toolchain
def test_the_film_modes_own_names_on_that_screen_only(tmp_path):
    fw = firmware(image(card.edits(LOOKS, SLOTS, load=False)))
    fw.call(0x400A195B)
    got = {}
    for screen in 0x1001, 0x1005, 0x1006, 0x1009, 0x100A, 0x2002:
        fw.poke(0x74134548, screen, 2)
        got[screen] = {m: name_calls(fw, m) for m in card.MODES}
    fw.run(tmp_path)
    for screen, names in got.items():
        assert {m: shown(c) for m, c in names.items()} == (PLAIN if 0x1005 <= screen <= 0x1009 else named(SLOTS)), hex(screen)


# --- the card ----------------------------------------------------------------------------------

HOLD, GO_ON, TAKE, GIVE, START, MOUNT, UNMOUNT, CARD_IN, BATTERY = (0x7BD04650, 0x7BD03CB0, 0x7BD0587D, 0x7BD03F9E, 0x400F1010, 0x400F19A1,
                                                                    0x40102660, 0x40101C37, 0x4000224C)


SCREEN = 0x4004AF74, 0x0F000002  # the keys of the FILM MODE button's screen
BACK, ON, LEFT, RIGHT = 15, 16, 3, 4


def turn(fw: Firmware, film: int, key: int, row: int = 0, shooting: int = 0x0B) -> dict:
    """A key on that screen: the film mode after it, whether the settings are sent and the screen is drawn."""
    if 0x40020AF0 not in fw.spied:
        fw.spy(0x40020AF0, 0x1005)
    for at, value, size in (0x7412E7F4, shooting, 1), (0x7412E820, film, 1), (0x74001D24, film, 1), (0x7412F88A, row, 2), (0x74132D9C, 0, 1), (0x741310D0, 0, 1):
        fw.poke(at, value, size)
    fw.call(SCREEN[0], d0=SCREEN[1], d1=key)
    fw.calls()  # the list of calls has an end
    return {"film": fw.peek(0x7412E820, 1), "sent": fw.peek(0x74132D9C, 1), "drawn": fw.peek(0x741310D0, 1)}


def look_at(fw: Firmware):
    """The names shown and the tables taken, film mode by film mode; call what it gives after `run`."""
    names, blocks, own = {m: name_calls(fw, m) for m in card.MODES}, {}, fw.peek(0x7BD91400, card.MOST * card.SIZE)
    for film, mode in enumerate(card.MODES):
        choose(fw, film, 0x0B)
        fw.call(0x7BC860F4, a0=SETTINGS, a1=BLOCK)
        blocks[mode] = fw.peek(BLOCK, 0x40)
    return lambda: ({m: shown(c) for m, c in names.items()},
                    {m: content(image([(0x7BD91400 - RAM, own.raw)], fw.image), b)[0] for m, b in blocks.items()})


def switch_on(tmp_path, work, cfg: str | bytes | None = None, lkg: str | bytes | None = None, card_in: int = 1, mount: int = 0, looks=LOOKS,
              first=SLOTS, picks=None, clicks=()):
    """The start with these files on the card: (film mode -> name shown, film mode -> curve, calls). `first`: the image's looks, `picks`:
    what the camera kept, `clicks`: (film mode, key) after the start."""
    files = [f.encode("ascii") if isinstance(f, str) else f or b"" for f in (cfg, lkg)]
    data = faked(work, image(card.edits(looks, first)), *files)
    # the startup task's code after the changed call: here it ends
    fw = firmware(image([(0x19A1, bytes.fromhex("df0008"))], data))
    fw.kernel()
    for at in HOLD, GO_ON, TAKE, GIVE, START, UNMOUNT, BATTERY:
        fw.spy(at)
    fw.spy(CARD_IN, card_in)
    fw.spy(MOUNT, mount)
    if picks is not None:
        fw.poke(card.KEPT[0], card.kept(picks))
    fw.call(0x4000199C)
    calls = fw.calls()
    for film, key in clicks:
        turn(fw, card.MODES.index(film), key)
    got, kept = look_at(fw), fw.peek(*card.KEPT)
    fw.run(tmp_path)
    return *got(), [c.at for c in calls], kept.raw


PLAIN = {"standard": "STANDARD", "dynamic": "DYNAMIC", "nature": "NATURE", "smooth": "SMOOTH", "nostalgic": "NOSTALGIC", "vibrant": "VIBRANT",
         "standard-bw": "STANDARD\u0f1c", "dynamic-bw": "DYNAMIC\u0f1c", "smooth-bw": "SMOOTH\u0f1c"}


def curves(slots: dict[str, card.CardLook]) -> dict:
    return {m: look.curves[140:210] for m, look in slots.items()}


ORDER = [BATTERY, CARD_IN, *[HOLD] * 51, TAKE, START, MOUNT, UNMOUNT, GIVE, *[GO_ON] * 51]


def named(slots: dict[str, str]) -> dict[str, str]:
    return PLAIN | {m: OF[x].label + "\u0f1c" * m.endswith("-bw") for m, x in slots.items()}


COLOUR, GREYS = [x.id for x in LOOKS if not x.bw], [x.id for x in LOOKS if x.bw]


@needs_stock
@needs_toolchain
def test_the_image_has_the_first_looks(tmp_path, work):
    names, tables, calls, kept = switch_on(tmp_path, work)
    assert calls == ORDER and names == named(SLOTS) and not any(kept)  # nothing is kept before something is picked
    want = curves({m: OF[k] for m, k in SLOTS.items()})
    assert {m: tables[m] for m in want} == want and tables["smooth"] == plain()[0x7FA4D2 + 140:][:70]


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("case", ["no card", "no file", "no mount", "empty", "too long", "other cameras", "only wrong ones"])
def test_without_a_list_the_picks_stay_and_every_look_is_offered(tmp_path, work, case):
    good = card.settings(["TriX"])
    cfg, more = {"no card": (good, {"card_in": 0}), "no file": (None, {}), "no mount": (good, {"mount": 0xC201}), "empty": ("\r\n", {}),
                 "too long": (good.ljust(4096), {}), "only wrong ones": ("gf1look.menu1=No\r\n", {}),
                 "other cameras": ("filmlook.slot1=Portra400\r\nxzlook.menu1=TealOrange\r\nlook.menu1=Velvia\r\n", {})}[case]
    picks = {"smooth": "Velvia", "standard-bw": "Ortho"}
    names, tables, calls, _ = switch_on(tmp_path, work, cfg, None, picks=picks, **more)
    assert names == named(picks) and tables["smooth"] == OF["Velvia"].curves[140:210]
    assert calls.count(HOLD) == calls.count(GO_ON) and calls.count(TAKE) == calls.count(GIVE)
    assert calls.count(MOUNT) == {"no card": 0, "no mount": 3}.get(case, 1)


@needs_stock
@needs_toolchain
def test_the_dial_goes_through_the_looks_and_back(tmp_path):
    """Panasonic's, every colour look, Panasonic's again; and the other way. Each click sends the settings and draws the screen."""
    fw = firmware(image(card.edits(LOOKS, load=False)))
    fw.kernel()
    steps = []
    for film, key, count in (2, ON, 7), (2, BACK, 7), (6, ON, 5), (8, BACK, 2):
        for _ in range(count):
            steps.append((film, key, turn(fw, film, key), name_calls(fw, card.MODES[film]), fw.peek(*card.KEPT)))
    fw.run(tmp_path)
    got = {}
    for film, key, state, name, kept in steps:
        assert (state["film"].u8(), state["sent"].u8(), state["drawn"].u8()) == (film, 1, 1)
        got.setdefault((film, key), []).append(shown(name))
    label = [OF[x].label for x in COLOUR]
    assert got[2, ON] == [*label, "NATURE", label[0]]
    assert got[2, BACK] == ["NATURE", *label[::-1], "NATURE"]
    grey = [OF[x].label + "\u0f1c" for x in GREYS]
    assert got[6, ON] == [*grey, "STANDARD\u0f1c", grey[0]] and got[8, BACK] == grey[:0:-1]
    assert steps[0][4].raw == card.kept({"nature": COLOUR[0]})
    assert steps[-1][4].raw == card.kept({"standard-bw": GREYS[0], "smooth-bw": GREYS[1]})


@needs_stock
@needs_toolchain
def test_elsewhere_the_dial_is_panasonics(tmp_path):
    """Other rows, MULTI FILM and My Film, scene modes and My Color, and left and right: as without our code."""
    cases = [(film, key, row, shooting) for film in range(12) for key in (BACK, ON, LEFT, RIGHT, 0x10003) for row in (0, 3)
             for shooting in (0x0B, 0x12, 0x47, 0x04, 0x44) if key not in (BACK, ON) or row or film > 8 or shooting in (0x04, 0x44)]
    results = []
    for name, data in ("old", plain()), ("new", image(card.edits(LOOKS, SLOTS, load=False))):
        (tmp_path / name).mkdir()
        fw = firmware(data)
        fw.kernel()
        got = [turn(fw, *case) for case in cases]
        kept = fw.peek(*card.KEPT)
        fw.run(tmp_path / name)
        results.append([tuple(x.u8() for x in g.values()) for g in got])
        assert not any(kept.raw)
    assert results[0] == results[1]


@needs_stock
@needs_toolchain
def test_the_camera_builds_the_new_picture(tmp_path):
    """From the click to the tables: what the menu sends, what the camera side takes, and what it builds from it."""
    fw = firmware(image(card.edits(LOOKS, load=False)))
    fw.kernel()
    turn(fw, 4, RIGHT)  # from Nostalgic to Vibrant
    turn(fw, 5, ON)
    turn(fw, 5, ON)
    fw.call(0x4001D53A)  # sends
    taken = fw.call(0x7BC468BB, a0=SETTINGS)
    settings = fw.peek(SETTINGS, 0x20)
    fw.call(0x7BC86081)
    block = fw.peek(BLOCK, 0x40)
    fw.run(tmp_path)
    assert taken.d0 & 1 and (settings.u8(0), settings.u8(0x1E)) == (0x0B, 5)
    assert content(fw.image, block) == look_content(OF[COLOUR[1]], settings.u8(0x1A), ())


@needs_stock
@needs_toolchain
def test_the_picks_outlive_power_off(tmp_path, work):
    """What the dial kept, put in a camera that starts again; also with other first looks and the looks in another order."""
    (tmp_path / "a").mkdir()
    names, _, _, kept = switch_on(tmp_path / "a", work, clicks=[("nature", ON), ("vibrant", BACK), ("dynamic", ON), ("smooth", ON), ("smooth", ON), ("dynamic-bw", BACK)])
    want = {"dynamic": "Bleach", "nature": "Gold200", "smooth": "Gold200", "nostalgic": "Bleach", "vibrant": "Gold200", "smooth-bw": "HP5"}
    assert names == named(want) and kept == card.kept(want)
    for n, (looks, first) in enumerate([(LOOKS, SLOTS), (LOOKS, {}), (LOOKS[::-1], {"smooth": "Velvia"})]):
        (tmp_path / str(n)).mkdir()
        again, _, _, still = switch_on(tmp_path / str(n), work, looks=looks, first=first, picks=want)
        assert again == named(want) and still == kept


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("at", [0, 5, 20, 41])
def test_spoilt_picks_do_not_count(tmp_path, at):
    raw = bytearray(card.kept({"nature": "Velvia", "smooth": "Gold200"}))
    raw[at] ^= 0x10
    fw = firmware(image(card.edits(LOOKS, SLOTS, load=False)))
    fw.poke(card.KEPT[0], bytes(raw))
    got = look_at(fw)
    fw.run(tmp_path)
    assert got()[0] == named(SLOTS)


@needs_stock
@needs_toolchain
def test_the_settings_file_says_what_the_dial_offers(tmp_path, work):
    cfg = ("GF1\r\ngf1look.menu3=TriX\r\ngf1look.menu2=Portra400\r\ngf1look.menu12=Velvia\r\ngf1look.menu4=Portra400\r\ngf1look.menu5=NoSuchLook\r\n"
           "gf1look.menu0=Bleach\r\ngf1look.menu41=Bleach\r\ngf1look.menu=Bleach\r\ngf1look.menu6x=Bleach\r\ngf1look.menu7 = Bleach\r\ngf1look.menu8=bleach\r\n"
           "gf1look.nature=Bleach\r\ngf1look.name=off\r\ngf1look.name=on\r\ngf1look.menu40=Gold200")  # the last line has no end
    order = ["Portra400", "Velvia", "Gold200"]
    for clicks, nature in enumerate([None, *order, None, order[0]]):
        (tmp_path / str(clicks)).mkdir()
        names, _, _, _ = switch_on(tmp_path / str(clicks), work, cfg, first={}, clicks=[("nature", ON)] * clicks + [("smooth-bw", ON)])
        assert names == named({**({"nature": nature} if nature else {}), "smooth-bw": "TriX"})


@needs_stock
@needs_toolchain
def test_a_look_no_longer_offered_is_panasonics(tmp_path, work):
    names, _, _, _ = switch_on(tmp_path, work, card.settings(["Velvia", "HP5"]), picks={"nature": "Portra400", "smooth": "Velvia", "smooth-bw": "HP5"})
    assert names == named({"smooth": "Velvia", "smooth-bw": "HP5"})


@needs_stock
@needs_toolchain
def test_names_can_be_turned_off(tmp_path, work):
    names, tables, _, _ = switch_on(tmp_path, work, card.settings(["Portra400"], False))
    assert names == PLAIN and tables["nature"] == OF["Portra400"].curves[140:210]


MINE, GREY = made("Mine", "My own look", seed=77), made("Grey", "My grey", True, 78)


@needs_stock
@needs_toolchain
def test_looks_of_your_own(tmp_path, work):
    lkg = card.generate(LOOKS, [("Gold200", MINE), ("Ortho", GREY)])
    picks = {"nature": "Mine", "smooth": "Mine", "standard-bw": "Grey", "vibrant": "Velvia", "dynamic": "Gold200"}
    names, tables, calls, _ = switch_on(tmp_path, work, card.settings(["Velvia", "Mine", "Grey", "Gold200"]), lkg, picks=picks)
    assert calls == ORDER
    assert names == PLAIN | {"nature": "My own look", "smooth": "My own look", "standard-bw": "My grey\u0f1c", "vibrant": "Velvia"}
    want = curves({"nature": MINE, "smooth": MINE, "standard-bw": GREY, "vibrant": OF["Velvia"]})
    assert {m: tables[m] for m in want} == want and tables["dynamic"] == plain()[0x4A3640 + 140:][:70]  # the replaced id is gone


def spoilt() -> dict[str, tuple[str, set[str]]]:
    """Files with a fault, and the looks of your own that still come through."""
    good = card.generate(LOOKS, [("Gold200", MINE), ("Ortho", GREY)])
    head, note, a, b = good.splitlines()
    end = "\r\n"
    def file(*lines):
        return end.join(lines) + end
    digit = 100
    return {"version": (file("looks=2", a, b), set()), "no version": (file(a, b), set()), "cut": (good[:-40], {"Mine"}),
            "cut in the middle": (file(head, a)[:900], set()), "a digit": (file(head, a[:digit] + ("0" if a[digit] != "0" else "1") + a[digit + 1:], b), {"Grey"}),
            "long id": (file(head, a.replace("|Mine|", "|" + "M" * 15 + "|"), b), {"Grey"}), "wrong kind": (file(head, a.replace("Gold200", "TriX"), b), {"Grey"}),
            "unknown": (file(head, a.replace("Gold200", "Gold201"), b), {"Grey"}), "twice": (file(head, a, a.replace("Mine", "Two"), b), {"Mine", "Grey"}),
            "same id": (file(head, a.replace("|Mine|", "|Velvia|"), b), {"Grey"}), "no line end": (good.rstrip(), {"Mine", "Grey"}),
            "unix": (good.replace("\r", ""), {"Mine", "Grey"}), "capitals": (file(head, a[:40] + a[40:].upper(), b), {"Grey"}),
            "too many fields": (file(head, a + "|1", b), {"Grey"}), "blank lines": (file("", "# hello", head, "", note, a, "", b, ""), {"Mine", "Grey"}),
            "rubbish": ("\xff\x00" * 3000, set())}


@needs_stock
@needs_toolchain
@pytest.mark.parametrize("fault", list(spoilt()))
def test_a_spoilt_entry_is_dropped_whole(tmp_path, work, fault):
    lkg, left = spoilt()[fault]
    names, tables, _, _ = switch_on(tmp_path, work, None, lkg.encode("latin-1"),
                                   picks={"nature": "Mine", "smooth-bw": "Grey", "vibrant": "Velvia"})
    want = {"nature": MINE} if "Mine" in left else {}
    want |= {"smooth-bw": GREY} if "Grey" in left else {}
    assert names == PLAIN | {"vibrant": "Velvia"} | {m: x.label + "\u0f1c" * x.bw for m, x in want.items()}
    assert {m: tables[m] for m in want} == curves(want) and tables["vibrant"] == OF["Velvia"].curves[140:210]


@needs_stock
@needs_toolchain
def test_every_look_replaced(tmp_path, work):
    """The largest file: one entry for each look, over many pieces of reading."""
    looks = [made(f"Look{i}", seed=i) for i in range(32)]
    own = [(x.id, made(f"Own{i}", seed=100 + i)) for i, x in enumerate(looks)]
    lkg = card.generate(looks, own)
    names, tables, _, _ = switch_on(tmp_path, work, None, lkg, looks=looks, first={},
                                   picks={"nature": "Own0", "smooth": "Own31", "vibrant": "Look5"})
    assert (names["nature"], names["smooth"], names["vibrant"]) == ("Own0", "Own31", "VIBRANT")
    assert tables["smooth"] == own[31][1].curves[140:210]


@needs_stock
@needs_toolchain
def test_spoilt_memory_gives_panasonics_looks(tmp_path):
    fw = firmware(image(card.edits(LOOKS, SLOTS, load=False)))
    fw.poke(0x7BD91300, b"\xff" * 0x100)
    names = {m: name_calls(fw, m) for m in card.MODES}
    fw.run(tmp_path)
    assert {m: shown(c) for m, c in names.items()} == PLAIN
