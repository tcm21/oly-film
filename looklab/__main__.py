"""looklab: make what the camera and other programs need from the look files.

    uv run looklab header [--looks looks] [--out plugin/filmlook/film_looks.h]
    uv run looklab check PHOTOS --stock <OLY_E_070_1302_0000_0000.BIN>
    uv run looklab cube --stock <OLY_E_070_1302_0000_0000.BIN> [--size 33] [--out out/cubes] [LOOK ...]
    uv run looklab xmp [LOOK | FILE.json ...] --stock <OLY_E_070_1302_0000_0000.BIN> [--out out/xmp]
    uv run looklab chart [--out out/chart]
    uv run looklab edit [PHOTO.JPG ...] --stock <OLY_E_070_1302_0000_0000.BIN> [--target FILE] [--port 8765]
    uv run looklab fit FILE.cube|FILE.xmp|EXPORTED-CHART.jpg --stock <OLY_E_070_1302_0000_0000.BIN> [--id ID] [--out out/fits]
    uv run looklab card REPLACE=LOOKFILE ... [--out out/FILMFX.LKS]
    uv run looklab gf1 LOOK|FILE.json --mode MODE --stock <OLY_E_070_1302_0000_0000.BIN> --gf1 <GF1__122.bin>
    uv run looklab gf1pick [PHOTO.JPG ...] [--port 8766]
    uv run looklab gf1build [--check]
    uv run looklab gf1card

`header` writes the plugin's look table. Run it after changing a file in looks/; the tests fail
while the two differ.

`check` says how far the camera model is from camera JPEGs: PHOTOS holds stock JPEGs (P / Natural,
gradation Normal, FILM LOOK OFF) and the same RAW files developed again with looks on.

`cube` writes looks as .cube files, all of them unless some are named. Keep them out of the
repository: they are computed from the firmware's tone curves.

`xmp` writes looks as Lightroom profiles (.xmp with the table in them), all of them unless some
are named, by id or as a look file such as one `fit` wrote. Keep them out of the repository too.

`edit` serves the look editor on this computer: the camera's controls, shown on camera JPEGs as the
camera would make them. --target shows a .cube, profile .xmp or exported chart beside it to aim at.

`chart` writes an image of colours to edit in Lightroom or elsewhere and export again; `fit` reads
the export as the edit's cube.

`fit` makes a look file from a .cube, a Lightroom profile with a table, or an exported chart, that takes the E-P2's stock JPEG (P / Natural, sRGB) to the
wanted one: a colour matrix, contrast and saturation. It also writes the fitted look's own cube, to
compare. It does not add the look to looks/.

`card` writes FILMFX.LKS, which replaces flashed looks from the card: each REPLACE=LOOKFILE names a
look of looks/ and a look file to take its place, whose file name is the new look's id. With --camera gf1 it writes FILMFX.LKG,
the same for the Panasonic GF1.

`gf1` writes a look's tone and colour as the curves and colour tables of a Panasonic GF1 film mode, in a text
file for `gf1fw patch --edits` (`--tone-only`: just the curves). It makes no firmware image. One look was tried
on a camera.

`gf1pick` serves a page on this computer that puts looks in the GF1's film modes and shows them on GF1 JPEGs (taken
in Standard, contrast 0). It writes looks/gf1.toml, which can be edited by hand too. `gf1build` makes the update file
of that slots file; so does the page's button. `gf1build --check` writes nothing: it says whether the slots file still
gives the last image that passed on the camera (lumixfw/known.toml). `gf1card` writes FILMFX.CFG for the card, the looks the
GF1's dial offers, for an image with every look in it ([card] in the slots file; docs/notes/gf1/16-card-looks.md: not on a camera yet).
"""

import argparse
from pathlib import Path

from . import card, header, looks

HEADER = looks.LOOKS_DIR.parent / "plugin" / "filmlook" / "film_looks.h"


def check(a: argparse.Namespace) -> None:
    from . import camera, photos  # numpy and Pillow, which `header` does without

    try:
        model = camera.Camera.from_stock(a.stock.read_bytes())
        table = looks.load(a.looks)
        if a.card:
            table = card.read(table, a.card.read_text(encoding="ascii"))
        got = photos.compare(model, a.photos, table)
    except (looks.LookError, photos.PhotoError, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    print("Oklab error x100 of 16 x 16 block means (untouched: the stock JPEG against the look's)")
    print(f"{'look':14} {'shots':>5} {'blocks':>7} {'mean':>5} {'p90':>5} {'untouched':>9}")
    for ident, r in got.items():
        print(f"{ident:14} {r['shots']:5} {r['blocks']:7} {r['mean']:5.2f} {r['p90']:5.2f} {r['untouched']:9.2f}")


def export_cubes(a: argparse.Namespace) -> None:
    from . import camera, cube, export

    try:
        by_id = {x.id: x for x in looks.load(a.looks)}
        unknown = sorted(set(a.ids) - set(by_id))
        if unknown:
            raise looks.LookError(f"no look {', '.join(unknown)}; there are {', '.join(by_id)}")
        model = camera.Camera.from_stock(a.stock.read_bytes())
        a.out.mkdir(parents=True, exist_ok=True)
        ids = a.ids or [i for i in by_id if i != "Off"]
        for ident in ids:
            notes = export.notes(by_id[ident])
            cube.write(a.out / f"{ident}.cube", export.cube(model, by_id[ident], a.size), notes)
            gaps = "; ".join(notes[2:])
            print(f"{ident}.cube" + (f"  ({gaps})" if gaps else ""))
    except (looks.LookError, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    print(f"{len(ids)} cubes of {a.size} points a side in {a.out}")


def export_xmp(a: argparse.Namespace) -> None:
    from . import camera, export, xmp

    try:
        by_id = {x.id: x for x in looks.load(a.looks)}
        wanted = []
        for name in a.ids or [i for i in by_id if i != "Off"]:
            if name.lower().endswith(".json"):
                path = Path(name)
                wanted.append(looks.parse(path.stem, looks.read_file(path)))
            elif name in by_id:
                wanted.append(by_id[name])
            else:
                raise looks.LookError(f"no look {name}; give an id ({', '.join(by_id)}) or a look file")
        model = camera.Camera.from_stock(a.stock.read_bytes())
        a.out.mkdir(parents=True, exist_ok=True)
        for x in wanted:
            gaps = "; ".join(export.notes(x)[2:])
            text = xmp.profile(export.cube(model, x, xmp.SIZE).table, f"E-P2 {x.label}", gaps, base=a.base)
            (a.out / f"E-P2 {x.id}.xmp").write_text(text, encoding="utf-8", newline="\n")
            print(f"E-P2 {x.id}.xmp" + (f"  ({gaps})" if gaps else ""))
    except (looks.LookError, xmp.XmpError, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    print(f"{len(wanted)} profiles in {a.out}")


def chart_file(a: argparse.Namespace) -> None:
    from . import chart

    try:
        a.out.mkdir(parents=True, exist_ok=True)
        chart.write(a.out / chart.NAME)
    except OSError as e:
        raise SystemExit(f"looklab: {e}")
    print(f"{a.out / chart.NAME} ({chart.WIDTH} x {chart.HEIGHT}): edit it, export it full size as sRGB,"
          " then `looklab fit` the export")


def read_wanted(path: Path):
    """(cube, warnings) of a .cube, a profile .xmp or an exported chart."""
    from . import chart, cube, xmp

    if path.suffix.lower() == ".xmp":
        return xmp.read(path)
    if path.suffix.lower() in (".jpg", ".jpeg", ".png"):
        return chart.read(path)
    return cube.read(path), []


def edit(a: argparse.Namespace) -> None:
    from . import camera, chart, cube, editor, xmp

    try:
        model = camera.Camera.from_stock(a.stock.read_bytes())
        target = None
        if a.target:
            target, left = read_wanted(a.target)
            for text in left:
                print(f"warning: {text}")
        out = looks.LOOKS_DIR.parent / "out"
        session = editor.Session(model, looks.load(a.looks), out / "edits", [out / "fits"], target)
        for path in a.photos:
            session.add_photo(path, path.name)
        server = editor.server(session, a.port, a.stock.resolve())
    except (looks.LookError, cube.CubeError, xmp.XmpError, chart.ChartError, editor.EditError, ValueError,
            OSError) as e:
        raise SystemExit(f"looklab: {e}")
    print(f"look editor: http://127.0.0.1:{server.server_address[1]}  (Ctrl+C to stop)", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


def gf1_slots(a: argparse.Namespace) -> None:
    from lumixfw.patch import Gf1Error

    from . import camera, gf1, gf1slots

    try:
        maker = gf1slots.Maker(camera.Camera.from_stock(a.stock.read_bytes()), a.gf1.read_bytes())
        if a.cmd == "gf1build":
            if a.check:
                print(maker.check(a.slots))
                return
            got = maker.build(a.slots)
            print("\n".join(got["slots"]))
            print(f"{got['path']}  build {got['build']:#x}  sha256 {got['sha256']}")
            print("Check the copy on the card with 'uv run gf1fw check'. An interrupted update can leave the camera unable to start.")
            return
        if a.cmd == "gf1card":
            for path in maker.write_card(a.slots, a.out):
                print(f"{path}: copy it to the card root")
            print("Only an image with [card] looks = \"on\" reads them, at switch-on. No such image was on a camera yet.")
            return
        session = gf1slots.Session(maker, a.slots)
        for path in a.photos:
            session.add_photo(path.read_bytes(), path.name)
        session.state()  # a bad slots file is better said here
        server = gf1slots.server(session, a.port)
    except (gf1slots.SlotError, looks.LookError, gf1.CurveError, Gf1Error, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    print(f"GF1 look slots: http://127.0.0.1:{server.server_address[1]}  (Ctrl+C to stop)", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


def fit_cube(a: argparse.Namespace) -> None:
    from . import camera, chart, cube, export, fit, xmp

    try:
        have = looks.load(a.looks)
        wanted, left = read_wanted(a.cube)
        for text in left:
            print(f"warning: {text}")
        label, tag, menu = fit.names(wanted.title or a.cube.stem)
        ident = a.id or "".join(c for c in a.cube.stem if c.isascii() and (c.isalnum() or c == "_"))[:14]
        data = {"label": a.label or label, "tag": a.tag or tag, "menu": a.menu or menu}
        if not ident or not all(data.values()):
            raise looks.LookError("no names to be had from the file: give --id, --label, --tag and --menu")
        model = camera.Camera.from_stock(a.stock.read_bytes())
        for warning in fit.warnings(wanted):
            print(f"warning: {warning}")
        got = fit.fit(model, wanted, fit.bound_of(have))
        data["matrix"] = [list(got.matrix[r:r + 3]) for r in (0, 3, 6)]
        data["picture"] = {"contrast": got.contrast, "saturation": got.saturation}
        if any(got.warmth):
            data["warmth"] = list(got.warmth)
        if got.curve:
            data["curve"] = dict(got.curve)
        if any(got.toning):
            data["toning"] = {"shadow": list(got.toning[:3]), "highlight": list(got.toning[3:])}
        look = looks.parse(ident, data)
        a.out.mkdir(parents=True, exist_ok=True)
        (a.out / f"{ident}.json").write_text(looks.dumps(data), encoding="ascii", newline="\n")
        preview = a.out / f"{ident}.cube"
        if preview.resolve() == a.cube.resolve():
            raise looks.LookError(f"{preview} is the cube being fitted: give another --id or --out")
        cube.write(preview, export.cube(model, look), export.notes(look))
    except (looks.LookError, cube.CubeError, xmp.XmpError, chart.ChartError, fit.FitError, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    print(f"contrast {got.contrast:+d}, saturation {got.saturation:+d}, warmth R {got.warmth[0]:+d} B {got.warmth[1]:+d}"
          f", highlight {got.curve.get('highlight', 0):+g}, shadow {got.curve.get('shadow', 0):+g}"
          f", toning {list(got.toning)}")
    print(f"Oklab error x100: mean {got.mean:.2f}, p90 {got.p90:.2f}; greys mean {got.grey_mean:.2f}, "
          f"max {got.grey_max:.2f}; untouched {got.untouched:.2f}")
    print("next best: " + ", ".join(f"c{c:+d} s{s:+d} {m:.2f}" for m, c, s in got.runners_up[:3]))
    largest = max(map(abs, camera.compose(got.matrix, camera.CAM)))
    if largest >= got.bound - 2:
        print(f"the matrix is at the limit of the range tried on the camera (0x{got.bound:X})")
    if any(x.id == ident for x in have):
        print(f"note: looks/ already has a look {ident}")
    print(f"{a.out / (ident + '.json')}, and its cube beside it")


def card_file_gf1(a: argparse.Namespace) -> None:
    """FILMFX.LKG: looks of your own for the GF1, each in place of a flashed one."""
    from lumixfw import cardlooks
    from lumixfw.patch import Gf1Error

    from . import camera, gf1, gf1slots

    try:
        maker = gf1slots.Maker(camera.Camera.from_stock(a.stock.read_bytes()), a.gf1.read_bytes(), a.looks)
        shadows = gf1slots.parse(gf1slots.SLOTS.read_text(encoding="utf-8")).shadows
        entries = []
        for item in a.entries:
            old, sep, path = item.partition("=")
            if not sep or not path:
                raise looks.LookError(f"{item}: give REPLACE=LOOKFILE, as Gold200=out/fits/MyFilm.json")
            path = Path(path)
            look = looks.parse(path.stem, looks.read_file(path))
            entries.append((old, maker.converted(path.as_posix(), look, look.id, shadows)))
        text = cardlooks.generate(maker.flashed(shadows), entries)
        out = a.out or looks.LOOKS_DIR.parent / "out" / "gf1" / "card" / cardlooks.LKG
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(text.encode("ascii"))
    except (gf1slots.SlotError, looks.LookError, gf1.CurveError, Gf1Error, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    for old, x in entries:
        print(f"{old} -> {x.id} ({x.label})")
    print(f"{out}: copy it to the card root. A FILMFX.CFG line can then name the new id: gf1look.menu1={entries[0][1].id}")


def card_file(a: argparse.Namespace) -> None:
    if a.camera == "gf1":
        return card_file_gf1(a)
    a.out = a.out or looks.LOOKS_DIR.parent / "out" / card.NAME
    from . import camera

    try:
        flashed = looks.load(a.looks)
        entries = []
        for item in a.entries:
            old, sep, path = item.partition("=")
            if not sep or not path:
                raise looks.LookError(f"{item}: give REPLACE=LOOKFILE, as Gold200=out/fits/MyFilm.json")
            path = Path(path)
            data = looks.read_file(path)
            entries.append((old, looks.parse(path.stem, data)))
        text = card.generate(flashed, entries)
        card.check_range(flashed, entries, camera.CAM)
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_bytes(text.encode("ascii"))
    except (looks.LookError, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    for old, x in entries:
        print(f"{old} -> {x.id} ({x.menu})")
        if x.id != old:
            print(f"  a FILMFX.CFG line naming {old} is no longer known: that slot takes its default")
    print(f"{a.out}: copy it to the card root as {card.NAME}")


def gf1_curves(a: argparse.Namespace) -> None:
    import numpy as np

    from lumixfw.patch import Gf1Error

    from . import camera, gf1, gf1colour

    try:
        if a.look.lower().endswith(".json"):
            look = looks.parse(Path(a.look).stem, looks.read_file(Path(a.look)))
        else:
            look = {x.id: x for x in looks.load(a.looks)}.get(a.look)
            if look is None:
                raise looks.LookError(f"no look {a.look} in {a.looks}")
        e_p2 = camera.Camera.from_stock(a.stock.read_bytes())
        t = gf1.tone(e_p2, look)
        base = a.mode if a.base == "own" else "standard"
        image = gf1.body(a.gf1.read_bytes())
        made = gf1.make(image, t, a.mode, base)
        colours = [] if a.tone_only or not gf1colour.fits(look, a.mode) else gf1colour.make(image, e_p2, look, made, a.mode, base)
        toned = gf1colour.toning(e_p2, look, made, colours) if colours else gf1colour.Toning((0, 0), 0.0, 0.0)
        gains = gf1colour.gains(look, toned)
        notes = gf1.notes(look, a.mode, bool(colours))
        if text := gf1.warmth_note(image, gains, a.mode, bool(colours), gf1colour.gains_name(look, toned)):
            notes.append(text)
        if colours and any(look.toning) and not any(toned.gains):
            notes.append("its toning is not in it: no red and blue gain comes near it")
        out = a.out or looks.LOOKS_DIR.parent / "out" / "gf1" / f"{look.id}-{a.mode}.txt"
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(gf1.edits(made, [f"{look.label} on the GF1's {a.mode} film mode, over its {base} curves", *notes])
                       + gf1colour.edits(colours)
                       + (gf1.gain_edits({a.mode: gains}) if colours else "") + gf1.exposure_edits([a.mode]),
                       encoding="utf-8", newline="\n")
    except (looks.LookError, gf1.CurveError, Gf1Error, ValueError, OSError) as e:
        raise SystemExit(f"looklab: {e}")
    v = np.array([0, 16, 32, 64, 96, 128, 160, 192, 224, 255])
    print("stock grey  " + " ".join(f"{i:3d}" for i in v))
    print("with look   " + " ".join(f"{i:3.0f}" for i in t(v / 255) * 255))
    for level, m in zip(gf1.LEVELS, made):
        state = "stock" if m.new == m.old else f"off by at most {m.miss:.1f} of 255"
        print(f"contrast {level:>2}: {m.at:#08x}  {state}" + (f", {m.capped} steps held at {gf1.WORD_MAX}" if m.capped else ""))
    for c in colours:
        print(f"colour, contrast {gf1.LEVELS[c.level]:>2}, {c.light:8}: off by {c.after:.1f} of 255 on average (95 % within {c.worst:.0f}); "
              f"{c.before:.1f} with the mode's stock colour")
    for line in notes:
        print(f"note: {line}")
    if t(0.0) > 0.002:
        print("note: the look lifts black, but a GF1 curve starts at 0: the darkest tones rise steeply instead")
    print(f"{out}: for `gf1fw patch --edits`. NOT TESTED ON ANY CAMERA")


def main() -> None:
    ap = argparse.ArgumentParser(prog="looklab", description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    h = sub.add_parser("header", help="the plugin's look table from looks/")
    h.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    h.add_argument("--out", type=Path, default=HEADER)
    c = sub.add_parser("check", help="the camera model against camera JPEGs")
    c.add_argument("photos", type=Path)
    c.add_argument("--stock", type=Path, required=True, help="the stock E-P2 1.3 image")
    c.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    c.add_argument("--card", type=Path, help="the FILMFX.LKS the camera had for these shots")
    k = sub.add_parser("card", help="looks for the card, replacing flashed ones")
    k.add_argument("entries", nargs="+", metavar="REPLACE=LOOKFILE")
    k.add_argument("--camera", choices=("ep2", "gf1"), default="ep2", help="gf1: FILMFX.LKG for the Panasonic GF1")
    k.add_argument("--out", type=Path, help=f"default out/{card.NAME}, for the GF1 out/gf1/card/FILMFX.LKG")
    k.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    images = looks.LOOKS_DIR.parents[1] / "firmware"
    k.add_argument("--stock", type=Path, default=images / "ep2-1.3" / "OLY_E_070_1302_0000_0000.BIN", help="for the GF1: the stock E-P2 1.3 image")
    k.add_argument("--gf1", type=Path, default=images / "gf1-1.22" / "GF1__122.bin", help="for the GF1: its stock 1.22 update file")
    e = sub.add_parser("cube", help="looks as .cube files")
    e.add_argument("ids", nargs="*", metavar="LOOK", help="look ids (file names in looks/); default all")
    e.add_argument("--stock", type=Path, required=True, help="the stock E-P2 1.3 image")
    e.add_argument("--size", type=int, choices=(17, 33, 65), default=33)
    e.add_argument("--out", type=Path, default=looks.LOOKS_DIR.parent / "out" / "cubes")
    e.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    m = sub.add_parser("xmp", help="looks as Lightroom profiles")
    m.add_argument("ids", nargs="*", metavar="LOOK", help="look ids or look files (.json); default all of looks/")
    m.add_argument("--stock", type=Path, required=True, help="the stock E-P2 1.3 image")
    m.add_argument("--out", type=Path, default=looks.LOOKS_DIR.parent / "out" / "xmp")
    m.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    m.add_argument("--base", default="", help='camera profile for RAW files, such as "Camera Natural"')
    d = sub.add_parser("edit", help="the look editor, in the browser")
    d.add_argument("photos", type=Path, nargs="*", metavar="PHOTO", help="stock E-P2 JPEGs to preview on")
    d.add_argument("--stock", type=Path, required=True, help="the stock E-P2 1.3 image")
    d.add_argument("--target", type=Path, help="a .cube, .xmp or exported chart to show beside the look")
    d.add_argument("--port", type=int, default=8765)
    d.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    t = sub.add_parser("chart", help="a colour chart to edit elsewhere and fit")
    t.add_argument("--out", type=Path, default=looks.LOOKS_DIR.parent / "out" / "chart")
    g = sub.add_parser("fit", help="a look file from a .cube, a profile .xmp or an exported chart")
    g.add_argument("cube", type=Path, help="from the stock JPEG to the wanted one: .cube, .xmp, or the chart exported")
    g.add_argument("--stock", type=Path, required=True, help="the stock E-P2 1.3 image")
    g.add_argument("--id", help="the look file's name; default from the cube's")
    g.add_argument("--label", help="at most 14 characters; default from the cube's title")
    g.add_argument("--tag", help="at most 4 characters")
    g.add_argument("--menu", help="at most 7 characters")
    g.add_argument("--out", type=Path, default=looks.LOOKS_DIR.parent / "out" / "fits")
    g.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    p = sub.add_parser("gf1", help="a look as a Panasonic GF1 film mode's curves and colour tables")
    p.add_argument("look", metavar="LOOK", help="a look id, or a look file (.json)")
    p.add_argument("--mode", required=True, choices=("standard", "dynamic", "nature", "smooth", "nostalgic", "vibrant",
                                                     "dynamic-bw", "smooth-bw"), help="the film mode to change")
    p.add_argument("--stock", type=Path, required=True, help="the stock E-P2 1.3 image (the look is defined on it)")
    p.add_argument("--gf1", type=Path, required=True, help="the stock GF1 1.22 update file, GF1__122.bin")
    p.add_argument("--base", choices=("standard", "own"), default="standard",
                   help="the stock curves the look goes on: Standard's (default) or the mode's own")
    p.add_argument("--tone-only", action="store_true", help="leave the mode's colour tables alone")
    p.add_argument("--out", type=Path, help="default out/gf1/LOOK-MODE.txt")
    p.add_argument("--looks", type=Path, default=looks.LOOKS_DIR)
    firmware = looks.LOOKS_DIR.parents[1] / "firmware"
    for name, what in ("gf1pick", "a page that puts looks in the GF1's film modes"), ("gf1build", "the GF1 update file of the slots file"), (
            "gf1card", "FILMFX.CFG for the GF1's card, from the slots file"):
        q = sub.add_parser(name, help=what)
        if name == "gf1pick":
            q.add_argument("photos", type=Path, nargs="*", metavar="PHOTO", help="GF1 JPEGs in Standard, contrast 0, to preview on")
            q.add_argument("--port", type=int, default=8766)
        if name == "gf1build":
            q.add_argument("--check", action="store_true",
                           help="write nothing: compare with the last image that passed on the camera (lumixfw/known.toml)")
        if name == "gf1card":
            q.add_argument("--out", type=Path, default=looks.LOOKS_DIR.parent / "out" / "gf1" / "card", metavar="FOLDER",
                           help="default out/gf1/card; the lines of other cameras in a FILMFX.CFG there stay")
        q.add_argument("--slots", type=Path, default=looks.LOOKS_DIR / "gf1.toml", help="default looks/gf1.toml")
        q.add_argument("--stock", type=Path, default=firmware / "ep2-1.3" / "OLY_E_070_1302_0000_0000.BIN",
                       help="the stock E-P2 1.3 image (the looks are defined on it)")
        q.add_argument("--gf1", type=Path, default=firmware / "gf1-1.22" / "GF1__122.bin", help="the stock GF1 1.22 update file")
    a = ap.parse_args()

    if a.cmd in ("gf1pick", "gf1build", "gf1card"):
        gf1_slots(a)
        return
    if a.cmd == "edit":
        edit(a)
        return
    if a.cmd == "gf1":
        gf1_curves(a)
        return
    if a.cmd == "chart":
        chart_file(a)
        return
    if a.cmd == "xmp":
        export_xmp(a)
        return
    if a.cmd == "card":
        card_file(a)
        return
    if a.cmd == "fit":
        fit_cube(a)
        return
    if a.cmd == "check":
        check(a)
        return
    if a.cmd == "cube":
        export_cubes(a)
        return
    try:
        table = looks.load(a.looks)
    except looks.LookError as e:
        raise SystemExit(f"looklab: {e}")
    a.out.write_text(header.generate(table), encoding="ascii", newline="\n")
    print(f"{a.out}: {len(table)} looks")


if __name__ == "__main__":
    main()
