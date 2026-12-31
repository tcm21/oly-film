"""Which look goes in which film mode of the Panasonic GF1: the slots file (looks/gf1.toml), the update file made from
it, and a page in the browser that edits it and shows the looks on GF1 photos.

The slots file is the only thing kept: the page writes it, and it can be edited by hand as well. A build starts from
Panasonic's file, so a slot without a look is Panasonic's original.

A preview is what the GF1 model gives (gf1colour.py): a JPEG taken in Standard is run back to R', G', B', then through
the slot's curve and colour tables at contrast 0. Needs numpy, Pillow and scipy.
"""

import argparse
import hashlib
import io
import json
import re
import struct
import tomllib
from dataclasses import dataclass, replace
from functools import cached_property
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Lock

import numpy as np
from PIL import Image

from lumixfw import cardlooks, flashpower, isomax, minshutter
from lumixfw import patch as gf1fw

from . import gf1, gf1colour, looks
from .camera import Camera, ycc
from .editor import MOST_UPLOAD, _jpeg, _small

ROOT = looks.LOOKS_DIR.parent
SLOTS = looks.LOOKS_DIR / "gf1.toml"
OUT = ROOT / "out" / "gf1" / "slots"
CARD = ROOT / "out" / "gf1" / "card"  # FILMFX.CFG and FILMFX.LKG, to copy to the card
KNOWN = Path(gf1fw.__file__).with_name("known.toml")  # the last image that passed on the camera
OWN = ROOT / "out" / "edits"  # where the look editor saves
PAGE = Path(__file__).with_name("gf1slots.html")
NAMES = {"standard": "Standard", "dynamic": "Dynamic", "nature": "Nature", "smooth": "Smooth", "nostalgic": "Nostalgic",
         "vibrant": "Vibrant", "dynamic-bw": "Dynamic B&W", "smooth-bw": "Smooth B&W"}
MIDDLE = 2  # contrast 0
POOR, ROUGH = 10, 5  # colour miss, of 255


class SlotError(Exception):
    pass


@dataclass(frozen=True)
class Slots:
    picks: dict[str, str]  # film mode -> look id, path of a look file, or ""
    last_build: int
    shadows: bool = False  # toning may use the black levels (gf1fw.levels), which change the RAW files too
    bw_tint: str = ""  # of the three black and white film modes together, as gf1fw's --bw-tint takes it, or ""
    manual: str = ""  # "c1": gf1fw.manual_movies
    open_gate: str = ""  # a size of gf1fw.open_gate, or ""
    card: str = ""  # "": the picks are built in. "trial": every look, the dial picks, these are the first. "on": and the card is read
    standard_bw: str = ""  # a black and white look for Standard B&W, only with `card`
    menu: tuple[str, ...] = ()  # the looks the dial offers, for FILMFX.CFG; none: all of them
    min_shutter: bool = False  # MIN. SHTR SPEED in the camera's menu (minshutter.py)
    off_is_max: bool = False  # ISO LIMIT SET at OFF: up to ISO 3200 (isomax.py)
    flash_power: bool = False  # the flash's power by the dial on FORCED FLASH ON (flashpower.py)


def parse(text: str) -> Slots:
    try:
        data = tomllib.loads(text)
    except tomllib.TOMLDecodeError as e:
        raise SlotError(f"not a valid slots file: {e}") from e
    picks, image = data.get("slots"), data.get("image")
    if not isinstance(picks, dict) or not isinstance(image, dict):
        raise SlotError("the slots file needs [slots] and [image]")
    picks = dict(picks)
    standard_bw = picks.pop("standard-bw", "")
    if wrong := set(picks) ^ set(NAMES):
        raise SlotError(f"[slots] must name each film mode once; wrong or missing: {', '.join(sorted(wrong))}")
    if not all(isinstance(v, str) for v in (standard_bw, *picks.values())):
        raise SlotError('a slot holds a look in quotes, or ""')
    last = image.get("last_build")
    if type(last) is not int or not gf1fw.STOCK_BUILD <= last < 0xFFFF:
        raise SlotError(f"last_build must be a number from {gf1fw.STOCK_BUILD:#x} up")
    tint = data.get("tint", {})
    if not isinstance(tint, dict) or set(tint) - {"bw"} or not isinstance(tint.get("bw", ""), str):
        raise SlotError('[tint] holds only bw = "sepia", "monochrome", "RED,BLUE" or ""')
    tint_edit(tint.get("bw", ""))
    toning = data.get("toning", {})
    if not isinstance(toning, dict) or set(toning) - {"shadows"} or not isinstance(toning.get("shadows", False), bool):
        raise SlotError("[toning] holds only shadows = true or false")
    movie = data.get("movie", {})
    if (not isinstance(movie, dict) or set(movie) - {"manual", "open_gate"} or movie.get("manual", "") not in ("", "c1")
            or movie.get("open_gate", "") not in ("", *gf1fw.OPEN_GATE)):
        raise SlotError(f'[movie] holds only manual = "c1" or "", and open_gate = "{'", "'.join(gf1fw.OPEN_GATE)}" or ""')
    card = data.get("card", {})
    menu = card.get("menu", []) if isinstance(card, dict) else None
    if (not isinstance(menu, list) or not all(isinstance(v, str) and v for v in menu) or set(card) - {"looks", "menu"}
            or card.get("looks", "") not in ("", "trial", "on")):
        raise SlotError('[card] holds only looks = "on", "trial" or "", and menu = ["Portra400", ...]')
    iso = data.get("iso_auto", {})
    if not isinstance(iso, dict) or set(iso) - {"min_shutter", "off_is_max"} or not all(isinstance(v, bool) for v in iso.values()):
        raise SlotError("[iso_auto] holds only min_shutter and off_is_max, each true or false")
    flash = data.get("flash", {})
    if not isinstance(flash, dict) or set(flash) - {"set_power"} or not isinstance(flash.get("set_power", False), bool):
        raise SlotError("[flash] holds only set_power = true or false")
    return Slots({m: picks[m] for m in NAMES}, last, toning.get("shadows", False), tint.get("bw", ""),
                 movie.get("manual", ""), movie.get("open_gate", ""), card.get("looks", ""), standard_bw, tuple(menu),
                 iso.get("min_shutter", False), iso.get("off_is_max", False), flash.get("set_power", False))


def movie_edits(slots: Slots) -> dict[str, list[tuple[int, bytes]]]:
    """What the slots file asks for movies, in words, and its edits."""
    out = {}
    if slots.manual:
        out["Movies on C1: manual exposure"] = gf1fw.manual_movies()
    if slots.open_gate:
        out[f"EXPERIMENTAL, Motion JPEG VGA: open gate, 4:3 at {slots.open_gate} (its last rows are black: crop them)"] = gf1fw.open_gate(slots.open_gate)
    return out


SHUTTER = "MIN. SHTR SPEED in the REC menu, for ISO AUTO in P and A"
ISO_MAX = "ISO LIMIT SET at OFF: ISO AUTO up to 3200 in P, A and S"
FLASH = "FORCED FLASH ON in the quick menu: the rear dial sets the power, full to 1/32"


def tint_edit(tint: str) -> tuple[int, bytes] | None:
    """The bytes of a black and white tint; None for ""."""
    if not tint:
        return None
    try:
        return gf1fw.tint(tint)
    except argparse.ArgumentTypeError as e:
        raise SlotError(f"[tint] bw = {e}") from e


def tint_colour(tint: str) -> tuple[float, float]:
    """Cb, Cr (0..1) of a tint, one step being 1 of 255 (measured, docs/notes/gf1/13-toning.md)."""
    if not tint:
        return 0.0, 0.0
    red, blue = struct.unpack("<hh", b"".join(bytes([v, 255 * (v > 127)]) for v in tint_edit(tint)[1][::2]))
    return blue / 255, red / 255


def rewrite(text: str, slots: Slots) -> str:
    """`text` with these values; comments and layout stay."""
    for mode, look in slots.picks.items():
        if not re.fullmatch(r"[\w./ -]*", look):
            raise SlotError(f"{look!r}: only letters, digits, spaces and _ - . / in a look's name")
        text = re.sub(rf"(?m)^(\s*{re.escape(mode)}\s*=\s*)(\"[^\"\n]*\"|'[^'\n]*')", lambda m: f'{m[1]}"{look}"', text)
    text = re.sub(r"(?m)^(\s*last_build\s*=\s*)\w+", lambda m: f"{m[1]}{slots.last_build:#x}", text)
    if parse(text) != slots:
        raise SlotError("the slots file is laid out in a way that cannot be changed here: edit it by hand")
    return text


def monochrome(look: looks.Look) -> bool:
    return look.matrix[:3] == look.matrix[3:6] == look.matrix[6:]


class Maker:
    """Turns looks into film mode tables, and keeps what it has worked out."""

    def __init__(self, camera: Camera, stock: bytes, looks_dir: Path = looks.LOOKS_DIR, own: Path = OWN):
        self.camera, self.stock, self.image = camera, stock, gf1.body(stock)
        self.looks_dir, self.own = looks_dir, own
        self.kept: dict = {}

    def choices(self) -> dict[str, looks.Look]:
        """What a slot can hold, by the name used in the slots file."""
        out = {x.id: x for x in looks.load(self.looks_dir) if x.id != "Off"}
        for path in sorted(self.own.glob("*.json")):
            try:
                key = path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else path.as_posix()
                out[key] = looks.parse(path.stem, looks.read_file(path))
            except looks.LookError:
                pass  # not a look file, or one being written
        return out

    def find(self, name: str, choices: dict | None = None) -> looks.Look:
        choices = self.choices() if choices is None else choices
        if name in choices:
            return choices[name]
        path = Path(name) if Path(name).is_absolute() else ROOT / name
        if name.lower().endswith(".json") and path.is_file():
            return looks.parse(path.stem, looks.read_file(path))
        raise SlotError(f"no look {name}")

    def make(self, mode: str, look: looks.Look):
        """(curves, colour tables) of this look in this mode."""
        if mode.endswith("-bw") != monochrome(look):
            raise SlotError(f"{look.label} is {'black and white' if monochrome(look) else 'a colour look'}: "
                            f"it cannot go in {NAMES[mode]}")
        key = mode, repr(look)
        if key not in self.kept:
            curves = gf1.make(self.image, gf1.tone(self.camera, look), mode)
            colours = gf1colour.make(self.image, self.camera, look, curves, mode) if gf1colour.fits(look, mode) else []
            self.kept[key] = curves, colours
        return self.kept[key]

    def toning(self, mode: str, look: looks.Look, shadows: bool = False) -> gf1colour.Toning:
        """What red and blue gains, and black levels if `shadows`, can do for the look's toning in this mode."""
        curves, colours = self.make(mode, look)
        key = "toning", mode, repr(look), shadows
        if key not in self.kept:
            self.kept[key] = gf1colour.toning(self.camera, look, curves, colours, shadows)
        return self.kept[key]

    def notes(self, mode: str, look: looks.Look, shadows: bool = False) -> dict:
        """How near the look comes in this mode, in words and as a number (None in black and white)."""
        _, colours = self.make(mode, look)
        if not colours:
            red, blue = gf1colour.flat_tint(self.camera, look) if any(look.toning) else (0, 0)
            return {"miss": None, "text": f'Tone only; for its toning set bw = "{red},{blue}" under [tint] in the slots file, for '
                                          "all black and white modes" if red or blue else "Tone only"}
        miss = max(c.after for c in colours if c.level == MIDDLE)
        text = "Poor match on the GF1" if miss > POOR else "Rough match" if miss >= ROUGH else "Close match"
        more = []
        toned = self.toning(mode, look, shadows)
        if warm := gf1.warmth_note(self.image, gf1colour.gains(look, toned), mode, what=gf1colour.gains_name(look, toned)):
            more.append(warm)
        if any(toned.levels):
            more.append("its shadows are tinted by black levels, in the RAW file too, not in live view")
        elif any(look.toning) and not any(toned.gains):
            more.append("its tint of shadows and highlights is not in it")
        if gf1.tone(self.camera, look)(0.0) > 0.002:
            more.append("its lifted black is only partly in it")
        if mode == "standard":
            more.append("Standard B&W changes too")
        return {"miss": round(miss, 1), "text": "; ".join([f"{text} (colour off by {miss:.1f} of 255)", *more])}

    def edits(self, picks: dict[str, str], bw_tint: str = "", shadows: bool = False) -> str:
        choices, out, gains, levels = self.choices(), [], {}, {}
        for mode, name in picks.items():
            if name:
                look = self.find(name, choices)
                curves, colours = self.make(mode, look)
                out.append(gf1.edits(curves, [f"{look.label} in {NAMES[mode]}"]) + gf1colour.edits(colours))
                if colours:
                    toned = self.toning(mode, look, shadows)
                    gains[mode], levels[mode] = gf1colour.gains(look, toned), toned.levels
        out += filter(None, [gf1.gain_edits(gains), gf1.level_edits(levels), gf1.exposure_edits([m for m, n in picks.items() if n])])
        if tint := tint_edit(bw_tint):
            out.append(f"# tint of the black and white film modes: {bw_tint}\n{tint[0]:#08x}={tint[1].hex()}\n")
        return "\n".join(out)

    def converted(self, name: str, look: looks.Look, ident: str, shadows: bool) -> cardlooks.CardLook:
        """A look as the camera's card code has it. The film mode does not matter: every look starts from Standard."""
        bw = monochrome(look)
        mode = "dynamic-bw" if bw else "nature"
        curves, colours = self.make(mode, look)
        more = {"sign": cardlooks.named(self.image, look.label, bw)}
        if colours:
            toned = self.toning(mode, look, shadows)
            tables = [gf1colour.pack(c.new) for c in sorted(colours, key=lambda c: (c.level, gf1colour.LIGHTS.index(c.light)))]
            more |= {"colour": b"".join(t[0] for t in tables), "hue": b"".join(t[1] for t in tables), "level": tuple(toned.levels),
                     "gain": tuple(round(gf1fw.GAIN_ONE * (1 + v / 1000)) for v in gf1colour.gains(look, toned))}
        return cardlooks.CardLook(ident, look.label, bw, b"".join(gf1.encode(c.new) for c in curves), **more)

    def flashed(self, shadows: bool) -> list[cardlooks.CardLook]:
        """Every look of looks/, in the order of the other cameras."""
        return [self.converted(x.id, x, x.id, shadows) for x in looks.load(self.looks_dir) if x.id != "Off"]

    def given(self, slots: Slots) -> dict[str, tuple[str, looks.Look]]:
        """Film mode, or place in the dial's list -> (id in the camera, look) of the slots that hold one."""
        choices, out, own = self.choices(), {}, {}
        ids = {x.id for x in looks.load(self.looks_dir)}
        for mode, name in {**slots.picks, "standard-bw": slots.standard_bw, **dict(enumerate(slots.menu))}.items():
            if not name:
                continue
            look = self.find(name, choices)
            if isinstance(mode, str) and mode.endswith("-bw") != monochrome(look):
                raise SlotError(f"{look.label} cannot go in {NAMES.get(mode, mode)}: colour, or black and white")
            ident = look.id
            if name not in ids:  # a look of your own: an id of its own, the same in every slot that has it
                ident = own.get(name) or next(x for x in (look.id, *(f"{look.id[:12]}_{n}" for n in range(2, 10))) if x not in ids | set(own.values()))
                own[name] = ident
            out[mode] = ident, look
        return out

    def card_edits(self, slots: Slots) -> list[tuple[int, bytes]]:
        flashed = self.flashed(slots.shadows)
        given = {m: v for m, v in self.given(slots).items() if isinstance(m, str)}
        have = {x.id for x in flashed}
        for ident, look in given.values():
            if ident not in have:
                flashed.append(self.converted(ident, look, ident, slots.shadows))
                have.add(ident)
        return cardlooks.edits(flashed, {m: ident for m, (ident, _) in given.items()}, load=slots.card == "on")

    def card_files(self, slots: Slots, template: str = "") -> tuple[str, str | None]:
        """FILMFX.CFG, the looks the dial offers, and FILMFX.LKG for looks of your own among them. Each of those takes over a flashed
        look that is not in the list; if the list names none, one that no film mode starts with."""
        given, flashed = self.given(slots), self.flashed(slots.shadows)
        have = [x.id for x in flashed]
        wanted = list(dict.fromkeys(ident for place, (ident, _) in given.items() if not slots.menu or isinstance(place, int)))
        menu = wanted if slots.menu else have + [ident for ident in wanted if ident not in have]
        entries, taken = [], set()
        for ident, look in dict(given.values()).items():
            if ident not in have and ident in menu:
                free = [x.id for x in reversed(flashed) if x.bw == monochrome(look) and x.id not in taken and x.id not in wanted]
                if not free:
                    raise SlotError(f"no flashed look is left for {look.label} to replace: take one out of the list")
                taken.add(free[0])
                entries.append((free[0], self.converted(ident, look, ident, slots.shadows)))
        text = cardlooks.settings([ident for ident in menu if ident not in taken], True, template)
        return text, cardlooks.generate(flashed, entries) if entries else None

    def write_card(self, path: Path, out: Path = CARD) -> list[Path]:
        """The card files of the slots file. What an earlier FILMFX.CFG there says for other cameras stays."""
        cfg, lkg = out / cardlooks.CFG, out / cardlooks.LKG
        old = cfg.read_text(encoding="ascii") if cfg.is_file() else ""
        settings, own = self.card_files(parse(path.read_text(encoding="utf-8")), old)
        out.mkdir(parents=True, exist_ok=True)
        cfg.write_bytes(settings.encode("ascii"))
        if own is None:
            lkg.unlink(missing_ok=True)
            return [cfg]
        lkg.write_bytes(own.encode("ascii"))
        return [cfg, lkg]

    def _table(self, slots: Slots) -> str:
        """The edits that a build of these slots makes, as gf1fw.read_edits takes them."""
        movies = movie_edits(slots)
        if slots.standard_bw and not slots.card:
            raise SlotError("Standard B&W has a slot of its own only with [card] looks")
        if not any(slots.picks.values()) and not slots.bw_tint and not movies and not (slots.card or slots.min_shutter or slots.off_is_max or slots.flash_power):
            raise SlotError("every slot is original: to go back, use Panasonic's own GF1__122.bin")
        parts, changes = [], dict(movies)
        if slots.card:
            what = {"on": f"every look, picked with the dial; {cardlooks.CFG} says which it offers", "trial": "every look, picked with the dial; the card is not read"}
            changes = {what[slots.card]: self.card_edits(slots), **movies}
            if tint := tint_edit(slots.bw_tint):
                changes[f"tint of the black and white film modes: {slots.bw_tint}"] = [tint]
        else:
            parts.append(self.edits(slots.picks, slots.bw_tint, slots.shadows))
        if slots.min_shutter:  # the looks' code and this one share a place: gf1fw takes them together
            ours = minshutter.edits([e for edits in changes.values() for e in edits])
            changes = {what: [e for e in edits if e[0] != minshutter.TEXT_AT] for what, edits in changes.items()} | {SHUTTER: ours}
        if slots.off_is_max:
            changes[ISO_MAX] = isomax.edits()
        if slots.flash_power:  # the same place again
            others = [e for edits in changes.values() for e in edits]
            changes = {what: [e for e in edits if e[0] != minshutter.TEXT_AT] for what, edits in changes.items()}
            changes[FLASH] = [e for e in flashpower.merge(others) if e[0] == minshutter.TEXT_AT or e not in others]
        parts += [f"# {what}\n" + "".join(f"{at:#08x}={new.hex()}\n" for at, new in edits) for what, edits in changes.items()]
        return "\n".join(parts)

    def check(self, path: Path, known: Path = KNOWN) -> str:
        """Whether the slots file at `path` still gives the last image that passed on the camera (`known`), and which that is. It is
        built again under its own number, in memory: no file is written and no number used up."""
        want = tomllib.loads(known.read_text(encoding="utf-8"))["image"]
        data = gf1fw.patch(self.stock, gf1fw.parse_edits(self._table(parse(path.read_text(encoding="utf-8")))), want["build"])
        got, name = hashlib.sha256(data).hexdigest(), f"image {want['build']:#x} of {want['test']}"
        if got != want["sha256"]:
            raise SlotError(f"different from {name}: sha256 {got}, not {want['sha256']}. "
                            f"Expected if {path.name} or a look in it was changed since; if not, the code makes another image now")
        return f"identical to {name}, sha256 {got}"

    def build(self, path: Path, out: Path = OUT) -> dict:
        """The update file of the slots file at `path`, with the next build number, which is then written back."""
        text = path.read_text(encoding="utf-8")
        slots = parse(text)
        lines, movies = self._table(slots), movie_edits(slots)
        now = replace(slots, last_build=slots.last_build + 1)
        out.mkdir(parents=True, exist_ok=True)
        table = out / "edits.txt"
        table.write_text(lines, encoding="utf-8", newline="\n")
        data = gf1fw.patch(self.stock, gf1fw.read_edits(table), now.last_build)  # checks sums and header, both ways
        image = out / "GF1__122.bin"
        image.write_bytes(data)
        path.write_text(rewrite(text, now), encoding="utf-8", newline="\n")
        more = [f"Black and white tint: {now.bw_tint}"] * bool(now.bw_tint) + list(movies) + [SHUTTER] * now.min_shutter + [ISO_MAX] * now.off_is_max + [FLASH] * now.flash_power
        held = [f"{NAMES[m]}: {n or 'original'}" for m, n in now.picks.items()]
        if now.standard_bw:
            held.append(f"Standard B&W: {now.standard_bw}")
        if now.card:
            held.append("Every look is in the image; these are the first, until the dial on the FILM MODE button's screen picks others")
        return {"path": str(image), "sha256": hashlib.sha256(data).hexdigest(), "build": now.last_build, "more": more, "slots": held + more}


# --- previews ----------------------------------------------------------------------------------

def _maker_note(note: bytes) -> dict[int, int]:
    if note[:9] != b"Panasonic":
        raise ValueError("no Panasonic maker note")
    n = struct.unpack_from("<H", note, 12)[0]
    rows = (struct.unpack_from("<HHIH", note, 14 + 12 * i) for i in range(n))
    return {tag: value for tag, kind, _, value in rows if kind == 3}


def undo(rgb: np.ndarray, tables, steps: int = 6) -> np.ndarray:
    """R', G', B' (0..1) that `tables` show as the JPEG `rgb`: gf1colour.picture backwards."""
    want = np.stack(ycc(rgb), -1)
    q = rgb.copy()
    for _ in range(steps):
        off = gf1colour.picture(q, tables) - want
        slope = np.stack([(gf1colour.picture(q + d, tables) - want - off) / 1e-3 for d in np.eye(3) * 1e-3], -1)
        q = np.clip(q - np.linalg.solve(slope + np.eye(3) * 1e-6, off[..., None])[..., 0], 0, 1)
    return q


class Photo:
    def __init__(self, name: str, rgb: np.ndarray, light: int, image: bytes):
        self.name, self.rgb, self.light, self.image = name, rgb, light, image  # light: 0 tungsten, 1 daylight tables

    @cached_property
    def linear(self) -> np.ndarray:
        """What goes into a film mode's curve, 0..16384. Takes seconds, so not before the photo is shown."""
        curve = gf1.decode(self.image[gf1.MODES["standard"][MIDDLE]:][:gf1.SIZE])
        x = np.linspace(0, 16384, 4097)
        base = gf1colour.read(self.image, gf1colour.places("standard", MIDDLE, self.light))
        return np.interp(undo(self.rgb, base) * gf1.FULL, curve.at(x) + x * 1e-9, x)


class Session:
    def __init__(self, maker: Maker, path: Path = SLOTS, out: Path = OUT, card: Path = CARD):
        self.maker, self.path, self.out, self.card_out = maker, path, out, card
        self.photos: list[Photo] = []
        self.lock = Lock()

    def add_photo(self, data: bytes, name: str) -> int:
        try:
            with Image.open(io.BytesIO(data)) as im:
                exif = im.getexif()
                note = _maker_note(exif.get_ifd(0x8769)[0x927C])
                rgb = _small(im)
        except Exception as e:
            raise SlotError(f"{name}: not a GF1 JPEG as the camera wrote it ({e})") from e
        if note.get(0x42) != 1 or note.get(0x2C) != MIDDLE:
            raise SlotError(f"{name}: take the photo in Standard with contrast 0; the preview starts from that")
        turn = {3: 2, 6: 3, 8: 1}.get(exif.get(0x0112, 1), 0)
        self.photos.append(Photo(name, np.rot90(rgb, turn), 0 if note.get(0x03) == 4 else 1, self.maker.image))
        return len(self.photos) - 1

    def shadows(self) -> bool:
        return parse(self.path.read_text(encoding="utf-8")).shadows

    def preview(self, at: int, mode: str, name: str) -> np.ndarray:
        """Photo `at` in this film mode, with this look in it or Panasonic's original."""
        if mode not in NAMES:
            raise SlotError(f"no film mode {mode}")
        photo, image = self.photos[at], self.maker.image
        curves, colours = self.maker.make(mode, self.maker.find(name)) if name else ([], [])
        curve = curves[MIDDLE].new if curves else gf1.decode(image[gf1.MODES[mode][MIDDLE]:][:gf1.SIZE])
        linear = photo.linear
        if colours:
            look = self.maker.find(name)
            toned = self.maker.toning(mode, look, self.shadows())
            linear = gf1colour.warmed(linear, gf1colour.gains(look, toned), toned.levels, photo.light)
        rgb = np.clip(curve.at(linear) / gf1.FULL, 0, 1)
        if mode.endswith("-bw"):
            y = ycc(rgb)[0]
            tint = parse(self.path.read_text(encoding="utf-8")).bw_tint if name else ""
            cb, cr = tint_colour(tint)
            return np.clip(gf1colour.to_rgb(np.stack([y, y * 0 + cb, y * 0 + cr], -1)), 0, 1)
        made = [c for c in colours if c.level == MIDDLE and c.light == gf1colour.LIGHTS[photo.light]]
        tables = made[0].new if made else gf1colour.read(image, gf1colour.places(mode, MIDDLE, photo.light))
        return np.clip(gf1colour.to_rgb(gf1colour.picture(rgb, tables)), 0, 1)

    @staticmethod
    def version(text: str) -> str:
        return hashlib.sha256(text.encode()).hexdigest()

    def state(self) -> dict:
        text = self.path.read_text(encoding="utf-8")
        slots, choices = parse(text), self.maker.choices()
        for name in filter(None, slots.picks.values()):  # a look file elsewhere, named by hand
            if name not in choices:
                choices[name] = self.maker.find(name, choices)
        return {"modes": NAMES, "picks": slots.picks, "version": self.version(text), "file": str(self.path),
                "last_build": slots.last_build, "card": slots.card,
                "looks": [{"name": k, "label": x.label or x.id, "own": "/" in k, "bw": monochrome(x)}
                          for k, x in choices.items()],
                "photos": [p.name for p in self.photos]}

    def _unchanged(self, version: str) -> str:
        text = self.path.read_text(encoding="utf-8")
        if self.version(text) != version:
            raise SlotError(f"{self.path.name} was changed outside this page: press Undo changes to load it")
        return text

    def save(self, picks: dict[str, str], version: str) -> None:
        text = self._unchanged(version)
        if set(picks) != set(NAMES):
            raise SlotError("a film mode is missing")
        choices = self.maker.choices()
        for mode, name in picks.items():
            if name:
                self.maker.make(mode, self.maker.find(name, choices))
        old = parse(text)
        new = rewrite(text, replace(old, picks={m: picks[m] for m in NAMES}))
        self.path.write_text(new, encoding="utf-8", newline="\n")

    def card(self, version: str) -> list[str]:
        self._unchanged(version)
        return [str(p) for p in self.maker.write_card(self.path, self.card_out)]

    def build(self, version: str) -> dict:
        self._unchanged(version)
        return self.maker.build(self.path, self.out)


def server(session: Session, port: int) -> ThreadingHTTPServer:
    """On 127.0.0.1 only, with the look editor's two checks (editor.server): the host's name, and a header on changes."""

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def _send(self, code: int, kind: str, body: bytes) -> None:
            self.send_response(code)
            for key, value in ("Content-Type", kind), ("Content-Length", str(len(body))), ("Cache-Control", "no-store"):
                self.send_header(key, value)
            self.end_headers()
            self.wfile.write(body)

        def _json(self, data, code: int = 200) -> None:
            self._send(code, "application/json", json.dumps(data).encode())

        def _answer(self, work) -> None:
            port = self.server.server_address[1]
            if self.headers.get("Host") not in (f"127.0.0.1:{port}", f"localhost:{port}"):
                return self._send(403, "text/plain", b"not here")
            try:
                with session.lock:
                    done = work()
            except (SlotError, looks.LookError, gf1.CurveError, gf1fw.Gf1Error, KeyError, ValueError, IndexError,
                    TypeError, AttributeError, OSError) as e:
                return self._json({"error": str(e)}, 400)
            if done is None:
                return self._send(404, "text/plain", b"no such thing")
            self._send(200, *done) if isinstance(done, tuple) else self._json(done)

        def do_GET(self):
            def work():
                if self.path == "/":
                    return "text/html; charset=utf-8", PAGE.read_bytes()
                if self.path == "/state":
                    return session.state()
            self._answer(work)

        def do_POST(self):
            if self.headers.get("X-EP2") != "1":
                return self._send(403, "text/plain", b"not here")

            def work():
                size = int(self.headers.get("Content-Length", 0))
                if not 0 <= size <= MOST_UPLOAD:
                    raise SlotError("too large")
                body = self.rfile.read(size)
                if self.path == "/photo":
                    name = "".join(c for c in self.headers.get("X-Name", "photo")[:80] if c.isprintable())
                    return {"photo": session.add_photo(body, name), "photos": [p.name for p in session.photos]}
                asked = json.loads(body)
                if self.path == "/notes":
                    return session.maker.notes(asked["mode"], session.maker.find(asked["look"]), session.shadows())
                if self.path == "/preview":
                    return "image/jpeg", _jpeg(session.preview(asked["photo"], asked["mode"], asked["look"]))
                if self.path == "/save":
                    session.save(asked["picks"], asked["version"])
                    return session.state()
                if self.path == "/card":
                    return {"written": session.card(asked["version"]), "state": session.state()}
                if self.path == "/build":
                    return {"built": session.build(asked["version"]), "state": session.state()}
            self._answer(work)

    return ThreadingHTTPServer(("127.0.0.1", port), Handler)
