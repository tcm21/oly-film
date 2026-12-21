"""The look-name text (plugin/filmlook/osdtext.c), built for the host: every look's label fits the
screen, the left pixel is a byte's low half, and removing it puts back what was under it, also after
the camera drew over it."""

import ctypes
import json
import re
import shutil
import subprocess
from pathlib import Path

import pytest

SRC = Path(__file__).resolve().parents[1] / "plugin" / "filmlook"
MAX, SCALE = 16, 2
W, H = MAX * 6 * SCALE + 2, 7 * SCALE + 2
PITCH, ROWS = 480, 240


class Line(ctypes.Structure):
    _fields_ = [("w", ctypes.c_uint16), ("pix", (ctypes.c_uint8 * W) * H)]


@pytest.fixture(scope="module")
def lib(tmp_path_factory):
    gcc = shutil.which("gcc")
    if not gcc:
        pytest.skip("no host gcc")
    so = tmp_path_factory.mktemp("osdtext") / "osdtext.so"
    subprocess.run([gcc, "-shared", "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror", "-o", str(so),
                    str(SRC / "osdtext.c")], check=True)
    return ctypes.CDLL(str(so))


def labels() -> list[str]:
    text = (SRC / "film_looks.h").read_text()
    block = re.search(r"main_film_labels\[MAIN_FILM_N\] = \{(.*?)\};", text, re.S).group(1)
    return re.findall(r'"([^"]*)"', block)


def render(lib, s: str) -> Line:
    t = Line()
    lib.osdtext_render(ctypes.byref(t), s.encode())
    return t


class Under(ctypes.Structure):
    _fields_ = [("pix", (ctypes.c_uint8 * W) * H)]


Y = 40


def call(lib, name: str, t: Line, u: Under, layer, x: int, *more: int) -> None:
    getattr(lib, f"osdtext_{name}")(ctypes.byref(t), ctypes.byref(u), layer, PITCH, x, Y, *more)


def intact(lib, t: Line, layer, x: int) -> bool:
    return bool(lib.osdtext_intact(ctypes.byref(t), layer, PITCH, x, Y))


def covered(lib, t: Line, u: Under) -> bool:
    return bool(lib.osdtext_covered(ctypes.byref(t), ctypes.byref(u)))


def fill(value: int):
    return (ctypes.c_uint8 * (PITCH * ROWS))(*[value * 0x11] * (PITCH * ROWS))


def pixel(layer, x: int, y: int) -> int:
    return layer[y * PITCH + x // 2] >> (4 if x & 1 else 0) & 0xF


def test_every_label_has_glyphs_and_fits(lib):
    assert len(labels()) > 20
    for label in labels():
        assert len(label) <= MAX, label
        assert re.fullmatch(r"[A-Za-z0-9 .\-]+", label), label
        t = render(lib, label)
        assert 0 < t.w <= 320, label
        # the last character left ink in its cell
        start = (len(label) - 1) * 6 * SCALE
        assert any(t.pix[y][x] == 2 for y in range(H) for x in range(start, t.w)), label


def test_outline_surrounds_the_body(lib):
    t = render(lib, "Tri-X 400")
    for y in range(H):
        for x in range(t.w):
            if t.pix[y][x] == 2:
                assert all(t.pix[y + dy][x + dx] in (1, 2) for dy in (-1, 0, 1) for dx in (-1, 0, 1))


@pytest.mark.parametrize("x", [100, 101])
def test_paint_and_restore(lib, x):
    t, u = render(lib, "Velvia 50"), Under()
    layer = fill(0)
    call(lib, "paint", t, u, layer, x, 1)
    for j in range(ROWS):
        for i in range(x - 2, x + t.w + 2):
            inside = 0 <= j - Y < H and 0 <= i - x < t.w
            assert pixel(layer, i, j) == (t.pix[j - Y][i - x] if inside else 0), (i, j)
    assert intact(lib, t, layer, x) and not covered(lib, t, u)
    call(lib, "restore", t, u, layer, x)
    assert not any(layer)


def test_a_menu_drawn_over_the_name_comes_back_whole(lib):
    t, u = render(lib, "Velvia 50"), Under()
    layer = fill(0)
    call(lib, "paint", t, u, layer, 100, 1)
    ctypes.memset(layer, 0x77, len(layer))  # the menu's background
    assert not intact(lib, t, layer, 100)
    call(lib, "paint", t, u, layer, 100, 0)
    assert covered(lib, t, u)
    call(lib, "restore", t, u, layer, 100)
    assert bytes(layer) == bytes(fill(7))


def test_part_of_a_histogram_under_the_name_is_not_a_menu(lib):
    t, u = render(lib, "Velvia 50"), Under()
    layer = fill(0)
    for y in range(Y, Y + H):  # opaque under the left third
        for x in range(100, 100 + t.w // 3, 2):
            layer[y * PITCH + x // 2] = 0x55
    before = bytes(layer)
    call(lib, "paint", t, u, layer, 100, 1)
    assert not covered(lib, t, u)
    call(lib, "restore", t, u, layer, 100)
    assert bytes(layer) == before


def test_menu_pixels_in_the_inks_own_colour_leave_no_hole(lib):
    t, u = render(lib, "Velvia 50"), Under()
    layer = fill(0)
    call(lib, "paint", t, u, layer, 100, 1)
    ctypes.memset(layer, 0x22, len(layer))  # a screen in the colour of the name's body
    call(lib, "paint", t, u, layer, 100, 0)
    ctypes.memset(layer, 0x77, len(layer))  # then one with only some of it
    for y in range(Y, Y + H):
        layer[y * PITCH + 110 // 2] = 0x22
    call(lib, "paint", t, u, layer, 100, 0)
    lib.osdtext_fill(ctypes.byref(t), ctypes.byref(u))
    call(lib, "restore", t, u, layer, 100)
    assert all(pixel(layer, x, y) for y in range(Y, Y + H) for x in range(100, 100 + t.w))


def test_what_already_matched_the_ink_comes_back(lib):
    t, u = render(lib, "Velvia 50"), Under()
    layer = fill(2)
    call(lib, "paint", t, u, layer, 100, 1)
    call(lib, "restore", t, u, layer, 100)
    assert bytes(layer) == bytes(fill(2))


def full_screen(lib, layer) -> bool:
    return bool(lib.osdtext_full_screen(layer, PITCH, Y))


def test_a_box_under_a_whole_short_name_is_not_a_menu(lib):
    t, u = render(lib, "Ortho"), Under()
    layer = fill(0)
    for y in range(Y - 10, Y + H + 10):  # a histogram-sized box, wider than the name
        for x in range(60, 260, 2):
            layer[y * PITCH + x // 2] = 0x55
    call(lib, "paint", t, u, layer, 130, 1)
    assert covered(lib, t, u) and not full_screen(lib, layer)
    assert full_screen(lib, fill(7))
    assert not full_screen(lib, fill(0))


BOX_X = (320 - 120) // 2


def paint_area(layer, x0: int, x1: int, value: int = 5) -> None:
    for y in range(Y, Y + H):
        for x in range(x0, x1, 2):
            layer[y * PITCH + x // 2] = value * 0x11


def is_menu(lib, layer) -> bool:
    return bool(lib.osdtext_menu(layer, PITCH, Y))


def test_a_full_screen_is_a_menu(lib):
    assert is_menu(lib, fill(1))
    assert not is_menu(lib, fill(0))


def test_a_box_without_the_edges_is_not_a_menu(lib):
    layer = fill(0)
    paint_area(layer, 40, 280)  # as the histogram's
    assert lib.osdtext_opaque(layer, PITCH, Y) == 100
    assert not is_menu(lib, layer)


def test_icons_at_the_edges_are_not_a_menu_even_with_a_name_up(lib):
    for label in labels():
        layer = fill(0)
        paint_area(layer, 0, 16)
        paint_area(layer, 304, 320)
        assert not is_menu(lib, layer)
        t, u = render(lib, label), Under()
        call(lib, "paint", t, u, layer, (320 - t.w) // 2, 1)
        assert not is_menu(lib, layer), label


def test_panel_lines_fit(lib):
    # the panel marks a line with < and >, and no look's name or strength value may be cut
    for label in labels():
        assert len(f"<{label}>") <= MAX, label
    assert len("<STRENGTH 100%>") <= MAX
    blank = bytes(render(lib, " ").pix)
    drawn = {c: bytes(render(lib, c).pix) for c in "<>%"}
    assert len(set(drawn.values()) | {blank}) == 4


def test_the_grain_line_draws_its_thirds(lib):
    """The panel's third line: "/" has a glyph of its own, and the longest text is not cut."""
    body = 2  # OSDTEXT_BODY
    assert any(body in row for row in render(lib, "/").pix)
    assert not any(body in row for row in render(lib, " ").pix)
    assert render(lib, "<GRAIN FULL>").w == len("<GRAIN FULL>") * 6 * SCALE - SCALE + 2


# The look tag: camera test 44's screens. Shots 1 and 2 were taken with other settings and are left
# out; 15 is ART, which the plugin hides by the mode, not by pixels.
TAG_X, TAG_Y = 8, 217
SCREENS = json.loads((Path(__file__).parent / "data" / "tag_screens.json").read_text())
SHOWN = {3, 4, 7, 9, 10, 15, 16, 17}
WHY_HIDDEN = {5: "Live Control", 6: "Super Control Panel", 8: "picture only", 11: "menu",
              12: "playback", 13: "playback", 14: "review picture", 18: "playback OK menu",
              19: "RAW Data Edit"}


def put_pixel(layer, x: int, y: int, v: int) -> None:
    i, shift = y * PITCH + x // 2, 4 if x & 1 else 0
    layer[i] = layer[i] & ~(0xF << shift) & 0xFF | v << shift


def screen(shot: int):
    """A layer holding what the rules read of a shot, and nothing else."""
    s, layer = SCREENS[str(shot)], fill(0)
    for x, v in zip((8, 34), s["box"], strict=True):
        put_pixel(layer, x, 8, v)
    for j, row in enumerate(s["grid"]):
        for i, c in enumerate(row):
            put_pixel(layer, 100 + 3 * i, 90 + 3 * j, int(c) * 3)
    for j, row in enumerate(s["spot"]):
        for i, c in enumerate(row):
            put_pixel(layer, TAG_X + i, TAG_Y + j, int(c, 16))
    return layer


def tag(lib, name: str, t: Line, layer):
    return getattr(lib, f"osdtext_tag_{name}")(ctypes.byref(t), layer, PITCH, TAG_X, TAG_Y)


@pytest.mark.parametrize("shot", sorted(map(int, SCREENS)))
def test_tag_shows_on_the_shooting_screens_only(lib, shot):
    t, layer = render(lib, "PORTRA"), screen(shot)
    shown = bool(lib.osdtext_tag_screen(layer, PITCH)) and bool(tag(lib, "free", t, layer))
    assert shown == (shot in SHOWN), WHY_HIDDEN.get(shot, "a shooting screen")


def test_tag_paints_and_erases_cleanly(lib):
    t, layer = render(lib, "CINE800"), screen(3)
    before = bytes(layer)
    tag(lib, "paint", t, layer)
    assert bytes(layer) != before and tag(lib, "free", t, layer)
    assert lib.osdtext_tag_screen(layer, PITCH)
    tag(lib, "erase", t, layer)
    assert bytes(layer) == before


def test_tag_erase_leaves_what_drew_over_it(lib):
    """Live Control's strip or a date can hold the ink's own black and white: not a pixel of it may
    be cleared."""
    t, layer = render(lib, "PORTRA"), fill(0)
    tag(lib, "paint", t, layer)
    for y in range(TAG_Y, TAG_Y + H):
        for x in range(TAG_X, TAG_X + t.w):
            put_pixel(layer, x, y, (1, 2, 8)[(x + y) % 3])
    strip = bytes(layer)
    assert not tag(lib, "free", t, layer)
    tag(lib, "erase", t, layer)
    assert bytes(layer) == strip


# RAW Data Edit's dialog: (x, y, colour) with Execute selected (test 44, dump 19).
DIALOG = [(x, y, 10) for x in (8, 60) for y in (8, 32)] + [(x, 142, 12) for x in (206, 306)] \
    + [(x, 175, 9) for x in (206, 306)] + [(x, 213, 14) for x in (8, 310)]
DUMPS = Path(__file__).resolve().parents[2] / "flashtest" / "ep2" / "44-screenprobe" / "result"


def found(lib, layer) -> int:
    return lib.osdtext_raw_dialog(layer, PITCH)


def test_raw_dialog_is_found_with_either_button_selected(lib):
    for swap in ({}, {12: 9, 9: 12}):
        layer = (ctypes.c_uint8 * (PITCH * ROWS))()
        for x, y, c in DIALOG:
            layer[y * PITCH + x // 2] |= swap.get(c, c) << (4 * (x % 2))
        assert found(lib, layer) == 15
        layer[120 * PITCH + 103] = 0x0C     # something above the buttons, as a longer list has
        assert found(lib, layer) == 11


def test_raw_dialog_is_found_with_an_icon_at_the_title_bars_right_end(lib):
    layer = (ctypes.c_uint8 * (PITCH * ROWS))()
    for x, y, c in DIALOG:
        layer[y * PITCH + x // 2] |= c << (4 * (x % 2))
    for y in range(4, 37):      # a low battery's icon, in the camera's test 59
        for x in range(260, 320, 2):
            layer[y * PITCH + x // 2] = 0x44
    assert found(lib, layer) == 15


@pytest.mark.skipif(not DUMPS.is_dir(), reason="no screen dumps (not in the repository)")
def test_raw_dialog_on_the_camera_dumps(lib):
    for shot in range(1, 20):
        for buf in (0, 1):
            data = (DUMPS / f"SCRN{shot:02d}P{buf}.BIN").read_bytes()
            layer = (ctypes.c_uint8 * (PITCH * ROWS))()
            for y in range(ROWS):
                layer[y * PITCH:y * PITCH + 160] = data[y * 160:(y + 1) * 160]
            assert (found(lib, layer) == 15) == (shot == 19), (shot, buf)


def busy():
    """A layer with something of every colour under the panel's place, as a histogram."""
    return (ctypes.c_uint8 * (PITCH * ROWS))(*[(i * 7 + i // PITCH) & 0xFF for i in range(PITCH * ROWS)])


def swap(lib, a: Line, ax: int, b: Line, bx: int, u: Under, layer) -> None:
    lib.osdtext_swap(ctypes.byref(a), ax, ctypes.byref(b), bx, ctypes.byref(u), layer, PITCH, Y)


@pytest.mark.parametrize("old, new", [("<PORTRA 400>", "<K64>"), ("<K64>", "<PORTRA 400>"),
                                      ("<STRENGTH 50%>", " STRENGTH 50% "), ("TONE", "TONE")])
def test_a_line_swapped_is_as_one_painted_anew(lib, old, new):
    a, b = render(lib, old), render(lib, new)
    ax, bx = (320 - a.w) // 2, (320 - b.w) // 2
    layer, fresh, u, uf = busy(), busy(), Under(), Under()
    call(lib, "paint", a, u, layer, ax, 1)
    swap(lib, a, ax, b, bx, u, layer)
    call(lib, "paint", b, uf, fresh, bx, 1)
    assert bytes(layer) == bytes(fresh)
    call(lib, "restore", b, u, layer, bx)
    assert bytes(layer) == bytes(busy())


def test_a_swap_after_the_camera_drew_over_part_of_the_line(lib):
    a, b = render(lib, "<PORTRA 400>"), render(lib, "<K64>")
    ax, bx = (320 - a.w) // 2, (320 - b.w) // 2
    layer, u = fill(0), Under()
    call(lib, "paint", a, u, layer, ax, 1)
    for y in range(Y, Y + H):  # the camera's redraw of the left half
        for x in range(ax, ax + a.w // 2):
            put_pixel(layer, x, y, 5)
    expect = fill(0)
    for y in range(Y, Y + H):
        for x in range(ax, ax + a.w // 2):
            put_pixel(expect, x, y, 5)
    swap(lib, a, ax, b, bx, u, layer)
    call(lib, "restore", b, u, layer, bx)
    assert bytes(layer) == bytes(expect)
