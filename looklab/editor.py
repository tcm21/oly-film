"""The look editor: a page in the browser, served from this computer, with the camera's own controls.

What it shows is the camera model's answer (camera.py), worked out here, so the page holds no
model of its own and nothing from the firmware. The controls are what a look can hold: the colour
matrix (rows summing to 1), contrast, saturation, sharpness, warmth (the R and B white balance gains, which
the plugin scales), Highlight and Shadow (the tone curve) and toning (per channel, in shadows and
highlights). The page names and signs its sliders as Lightroom does (Temp and Tint, Shadows, Color
Grading) and turns them into these. A look's other fields (grain, halation, Color Chrome, white balance shift, colour maps)
are not edited, but a saved look keeps them. Saved looks go to out/edits/; a look can also be
downloaded as a .cube or a Lightroom .xmp profile.

A preview of a photo is the look at FILM STRENGTH 100% on that stock JPEG, with the camera matrix,
contrast and saturation the camera recorded in it. Needs numpy, Pillow and scipy.
"""

import io
import json
from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Lock

import numpy as np
from PIL import Image

from . import card, chart, export, fit, looks, photos, slots, xmp
from .camera import CAM, SATURATION, Camera, change_of, compose, oklab
from .cube import Cube
from .cube import text as cube_text

PAGE = Path(__file__).with_name("editor.html")
LONG_SIDE = 900  # preview pixels
MOST_UPLOAD = 40 << 20
EXPORT_CUBE_SIZE = 33
CHART = "colour chart"
OFF_DIAGONAL = (1, 2, 3, 5, 6, 7)
_LUMA = np.array([0.299, 0.587, 0.114])


class EditError(Exception):
    pass


# --- controls <-> matrix -----------------------------------------------------------------------

def extras_of(look: looks.Look) -> dict:
    """The fields of a look the editor does not edit, as a look file holds them (none that are 0)."""
    out = {}
    if look.grain_level:
        out["grain"] = {"level": look.grain_level, **({"size": look.grain_size} if look.grain_size else {})}
    if look.halation:
        out["halation"] = look.halation
    if look.cce or look.fx_blue != 0:
        out["color_chrome"] = {"effect": look.cce, "fx_blue": look.fx_blue}
    if any(look.wb_shift):
        out["wb_shift"] = list(look.wb_shift)
    if look.maps is not None:
        out["maps"] = look.maps
    return out


def controls_of(look: looks.Look) -> dict:
    """The sliders that give back exactly this look."""
    m = np.reshape(look.matrix, (3, 3)) / looks.ONE * 100
    mono = look.matrix[:3] == look.matrix[3:6] == look.matrix[6:]
    return {"mix": [0.0] * 6 if mono else [float(m.ravel()[k]) for k in OFF_DIAGONAL],
            "strength": 100.0, "hue": 0.0, "mono": mono,
            "weights": [float(m[0, 0]), float(m[0, 1])] if mono else [30.0, 59.0],
            "contrast": look.picture.get("contrast"), "saturation": look.picture.get("saturation"),
            "sharpness": look.picture.get("sharpness"),
            "warmth": list(look.warmth),
            "curve": {k: float(look.curve.get(k, 0.0)) for k in looks.CURVES},
            "toning": list(look.toning),
            "keep": {k: v for k, v in look.picture.items() if k == "noise_filter"},
            "other": extras_of(look)}


def matrix_of(controls: dict) -> tuple[int, ...]:
    """The look matrix (Q12) the sliders stand for: the channel mixer, then colour strength,
    then a hue turn; or one grey from three weights."""
    if controls["mono"]:
        r, g = (float(v) / 100 for v in controls["weights"])
        return fit.q12(np.tile([r, g, 1 - r - g], (3, 1)))
    p = np.array(controls["mix"], float) / 100
    mix = np.zeros((3, 3))
    mix[~np.eye(3, dtype=bool)] = p
    np.fill_diagonal(mix, 1 - mix.sum(1))
    s = float(controls["strength"]) / 100
    strength = s * np.eye(3) + (1 - s) * np.tile(_LUMA, (3, 1))
    # a turn about the grey axis keeps greys, so its rows sum to 1 too
    a = np.radians(float(controls["hue"]))
    cross = np.array([[0, -1, 1], [1, 0, -1], [-1, 1, 0]]) / np.sqrt(3)
    turn = np.cos(a) * np.eye(3) + np.sin(a) * cross + (1 - np.cos(a)) * np.ones((3, 3)) / 3
    m = turn @ strength @ mix
    if not np.all(np.abs(m) < 7):
        raise EditError("the sliders give a matrix too large to store")
    return fit.q12(m)


def warmth_of(controls: dict) -> tuple[int, int]:
    """The look's warmth [R, B], per mille of the white balance gains (none: 0, 0)."""
    got = controls.get("warmth") or (0, 0)
    try:
        r, b = (int(round(float(v))) for v in got)
    except (TypeError, ValueError) as e:
        raise EditError("warmth must be two numbers") from e
    if max(abs(r), abs(b)) > looks.WARMTH_MAX:
        raise EditError(f"warmth must be within +-{looks.WARMTH_MAX}")
    return r, b


def curve_of(controls: dict) -> dict:
    """The look's Highlight and Shadow in steps, to a tenth; only those that are not 0."""
    got = controls.get("curve") or {}
    out = {}
    for key in looks.CURVES:
        try:
            v = round(float(got.get(key, 0.0)), 1)
        except (TypeError, ValueError) as e:
            raise EditError(f"{key} must be a number") from e
        if not -4 <= v <= 4:
            raise EditError(f"{key} must be within -4..4")
        if v:
            out[key] = v
    return out


def toning_of(controls: dict) -> list[int]:
    """The look's toning: shadow R, G, B then highlight R, G, B, per mille (none: all 0)."""
    got = controls.get("toning") or [0] * 6
    try:
        values = [int(round(float(v))) for v in got]
    except (TypeError, ValueError) as e:
        raise EditError("toning must be six numbers") from e
    if len(values) != 6 or max(map(abs, values), default=0) > looks.TONING_MAX:
        raise EditError(f"toning must be six values within +-{looks.TONING_MAX}")
    return values


def picture_of(controls: dict) -> dict:
    out = dict(controls.get("keep") or {})
    for key in ("contrast", "saturation", "sharpness"):
        if controls.get(key) is not None:
            out[key] = controls[key]
    return out


# --- the session -------------------------------------------------------------------------------

@dataclass
class Photo:
    name: str
    rgb: np.ndarray      # (h, w, 3), 0..1
    cam: tuple           # the camera's Q7 matrix for it
    contrast: int
    saturation: int
    linear: np.ndarray   # after the camera's matrix
    stock: np.ndarray    # the model with no look: what it does not give back of rgb
    note: str = ""


def _small(image: Image.Image) -> np.ndarray:
    image = image.convert("RGB")
    image.thumbnail((LONG_SIDE, LONG_SIDE), Image.Resampling.LANCZOS)
    return np.asarray(image, float) / 255


def _jpeg(rgb: np.ndarray) -> bytes:
    out = io.BytesIO()
    Image.fromarray(np.rint(np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(out, "JPEG", quality=95,
                                                                            subsampling=0)
    return out.getvalue()


class Session:
    def __init__(self, camera: Camera, flashed: list[looks.Look], out: Path, folders=(), target: Cube | None = None):
        self.camera, self.flashed, self.out, self.target = camera, flashed, out, target
        self.folders = [Path(f) for f in folders]  # more look files to start from
        self.bound = fit.bound_of(flashed)
        self.photos: list[Photo] = []
        self.lock = Lock()
        small = Image.fromarray(chart.image()).resize((LONG_SIDE, LONG_SIDE * chart.ROWS // chart.COLS),
                                                      Image.Resampling.NEAREST)
        self._add(CHART, np.asarray(small, float) / 255, CAM, 0, 0)

    def _add(self, name, rgb, cam, contrast, saturation, note="") -> int:
        if saturation not in SATURATION:
            note = f"shot with saturation {saturation:+d}, which the model does not have. {note}"
        linear = self.camera.linear(rgb, contrast, saturation)
        stock = self.camera.render(linear, contrast, saturation)
        self.photos.append(Photo(name, rgb, tuple(cam), contrast, saturation, linear, stock, note))
        return len(self.photos) - 1

    def add_photo(self, path_or_bytes, name: str) -> int:
        """An E-P2 JPEG as the camera wrote it: its own settings are read from it."""
        data = path_or_bytes if isinstance(path_or_bytes, bytes) else Path(path_or_bytes).read_bytes()
        try:
            with Image.open(io.BytesIO(data)) as im:
                exif = im.getexif().get_ifd(0x8769)
                matrix, contrast, saturation = photos.maker_note(exif[0x927C])
                rgb = _small(im)
                if im.getexif().get(0x0112, 1) in (3, 6, 8):
                    rgb = np.rot90(rgb, {3: 2, 6: 3, 8: 1}[im.getexif()[0x0112]])
        except Exception as e:
            raise EditError(f"{name}: not an E-P2 JPEG as the camera wrote it ({e})") from e
        note = ""
        if max(abs(a - b) for a, b in zip(matrix, CAM)) > 8:
            note = "Its colour matrix is far from the usual one: was FILM LOOK off for this shot?"
        return self._add(name, rgb, matrix, contrast, saturation, note)

    def starts(self) -> dict[str, looks.Look]:
        out = {x.id: x for x in self.flashed}
        for folder in [*self.folders, self.out]:
            for path in sorted(folder.glob("*.json")):
                try:
                    out[f"{folder.name}/{path.stem}"] = looks.parse(path.stem, looks.read_file(path))
                except looks.LookError:
                    pass  # not a look file, or one being written
        return out

    def state(self) -> dict:
        return {"starts": [{"key": k, "id": x.id, "label": x.label, "tag": x.tag, "menu": x.menu,
                            "controls": controls_of(x)} for k, x in self.starts().items()],
                "photos": [{"name": p.name, "note": p.note} for p in self.photos],
                "slots": [x.id for x in self.flashed[1:]], "target": self.target is not None,
                "pick": self.pick_state()}

    def _template(self) -> str:
        try:
            return slots.DEFAULT_CFG.read_text(encoding="ascii")
        except OSError:
            return "# FILMFX.CFG\r\n"

    def pick_state(self) -> dict:
        """The eight slots as the default card file has them, and what each may be set to."""
        have = [x.id for x in self.flashed[1:]]
        now = [x if x in have else None for x in slots.current(self._template())]
        spare = iter(x for x in have if x not in now)
        now = [x or next(spare) for x in now]
        own = [{"key": k, "label": x.label or x.id} for k, x in self.starts().items() if "/" in k]
        return {"now": now, "own": own, "folder": str(self.out.parent / "slots")}

    def pick(self, picks: list[str]) -> tuple[list, bool]:
        """Write FILMFX.CFG (and FILMFX.LKS, if some slot holds a look of yours) to out/slots/."""
        own = {k: x for k, x in self.starts().items() if "/" in k}
        cfg, lks, entries = slots.plan(self.flashed, [str(x) for x in picks], own, self._template(), CAM)
        return slots.write(self.out.parent / "slots", cfg, lks), bool(entries)

    def picture(self, at: int, view: str) -> bytes:
        photo = self.photos[at]
        if view == "target" and self.target is not None:
            return _jpeg(self.target.apply(photo.rgb))
        return _jpeg(photo.rgb)

    def render(self, at: int, controls: dict) -> np.ndarray:
        """The camera's JPEG of photo `at` with a look of these controls, as export.render does it."""
        p = self.photos[at]
        matrix = matrix_of(controls)
        picture = picture_of(controls)
        change = change_of(matrix, p.cam, warmth_of(controls))
        toning = toning_of(controls)
        got = self.camera.render(p.linear @ change.T, picture.get("contrast", p.contrast),
                                 picture.get("saturation", p.saturation), curve_of(controls) or None,
                                 toning if any(toning) else None)
        if matrix[:3] == matrix[3:6] == matrix[6:]:
            return got
        return np.clip(p.rgb + got - p.stock, 0, 1)

    def preview(self, at: int, controls: dict) -> tuple[bytes, dict]:
        got = self.render(at, controls)
        matrix = matrix_of(controls)
        composed = compose(matrix, CAM)
        largest = max(map(abs, composed))
        warnings = []
        if largest >= card.FL_LIMIT:
            warnings.append("Too strong: the camera would leave the picture stock.")
        elif largest > self.bound:
            warnings.append(f"Stronger than any look tried on the camera (0x{largest:X} > 0x{self.bound:X}): "
                            "it cannot be saved.")
        if controls.get("saturation") not in (None, *SATURATION):
            warnings.append("This saturation step is not modelled: the preview shows 0.")
        info = {"matrix": [list(matrix[r:r + 3]) for r in (0, 3, 6)], "warnings": warnings}
        if self.target is not None:
            want = self.target.apply(self.photos[at].rgb[::3, ::3])
            info["error"] = float(np.linalg.norm(oklab(got[::3, ::3]) - oklab(want), axis=-1).mean() * 100)
        return _jpeg(got), info

    def export(self, controls: dict, ident: str, label: str, kind: str) -> tuple[str, bytes, list[str]]:
        """(file name, content, what the file leaves out) of the look as a .cube or a Lightroom .xmp
        profile, from the stock JPEG, as `looklab cube` and `looklab xmp` make them. No card limits."""
        if kind not in ("cube", "xmp"):
            raise EditError("export a cube or an xmp")
        _, look = self._look(controls, ident, label or ident, "", "")
        notes = export.notes(look)
        if kind == "cube":
            table = export.cube(self.camera, look, EXPORT_CUBE_SIZE)
            return f"{ident}.cube", cube_text(table, notes).encode(), notes[2:]
        table = export.cube(self.camera, look, xmp.SIZE)
        text = xmp.profile(table.table, f"E-P2 {look.label}", "; ".join(notes[2:]))
        return f"E-P2 {ident}.xmp", text.encode(), notes[2:]

    @staticmethod
    def _look(controls: dict, ident: str, label: str, tag: str, menu: str) -> tuple[dict, looks.Look]:
        matrix = matrix_of(controls)
        data = {"label": label, "tag": tag, "menu": menu,
                "matrix": [list(matrix[r:r + 3]) for r in (0, 3, 6)], "picture": picture_of(controls)}
        if any(warmth_of(controls)):
            data["warmth"] = list(warmth_of(controls))
        if curve_of(controls):
            data["curve"] = curve_of(controls)
        toning = toning_of(controls)
        if any(toning):
            data["toning"] = {"shadow": toning[:3], "highlight": toning[3:]}
        data.update(controls.get("other") or {})
        return data, looks.parse(ident, data)

    def save(self, controls: dict, ident: str, label: str, tag: str, menu: str, slot: str) -> Path:
        """Write out/edits/<ident>.json, if the card would take it in place of `slot`."""
        data, look = self._look(controls, ident, label, tag, menu)
        if not all((label, tag, menu)):
            raise EditError("give a label, a tag and a menu name")
        card.generate(self.flashed, [(slot, look)])
        card.check_range(self.flashed, [(slot, look)], CAM)
        self.out.mkdir(parents=True, exist_ok=True)
        path = self.out / f"{ident}.json"
        path.write_text(looks.dumps(data), encoding="ascii", newline="\n")
        return path


# --- the server --------------------------------------------------------------------------------

def server(session: Session, port: int, stock: Path) -> ThreadingHTTPServer:
    """On 127.0.0.1 only. Requests must name it as their host, and a change must carry the header
    X-EP2, which another site's page cannot send without permission this never gives."""

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def _send(self, code: int, kind: str, body: bytes, headers=()) -> None:
            self.send_response(code)
            for key, value in (("Content-Type", kind), ("Content-Length", str(len(body))),
                               ("Cache-Control", "no-store"), *headers):
                self.send_header(key, value)
            self.end_headers()
            self.wfile.write(body)

        def _json(self, data, code: int = 200) -> None:
            self._send(code, "application/json", json.dumps(data).encode())

        def _local(self) -> bool:
            port = self.server.server_address[1]
            return self.headers.get("Host") in (f"127.0.0.1:{port}", f"localhost:{port}")

        def do_GET(self):
            if not self._local():
                return self._send(403, "text/plain", b"not here")
            path, _, query = self.path.partition("?")
            try:
                with session.lock:
                    if path == "/":
                        return self._send(200, "text/html; charset=utf-8", PAGE.read_bytes())
                    if path == "/state":
                        return self._json(session.state())
                    if path == "/picture":
                        args = dict(x.split("=", 1) for x in query.split("&") if "=" in x)
                        return self._send(200, "image/jpeg", session.picture(int(args["photo"]), args.get("view", "")))
                return self._send(404, "text/plain", b"no such thing")
            except (KeyError, ValueError, IndexError) as e:
                return self._json({"error": str(e)}, 400)

        def do_POST(self):
            if not self._local() or self.headers.get("X-EP2") != "1":
                return self._send(403, "text/plain", b"not here")
            try:
                size = int(self.headers.get("Content-Length", 0))
                if not 0 <= size <= MOST_UPLOAD:
                    raise EditError("too large")
                body = self.rfile.read(size)
                with session.lock:
                    if self.path == "/photo":
                        name = "".join(c for c in self.headers.get("X-Name", "photo")[:80] if c.isprintable())
                        return self._json({"photo": session.add_photo(body, name), **session.state()})
                    asked = json.loads(body)
                    if self.path == "/render":
                        image, info = session.preview(asked["photo"], asked["controls"])
                        headers = [("X-Info", json.dumps(info))]
                        return self._send(200, "image/jpeg", image, headers)
                    if self.path == "/save":
                        path = session.save(asked["controls"], asked["id"], asked["label"], asked["tag"],
                                            asked["menu"], asked["slot"])
                        return self._json({"path": str(path), "commands": [
                            f'uv run looklab card "{asked["slot"]}={path}"',
                            f'uv run looklab xmp "{path}" --stock "{stock}"']})
                    if self.path == "/export":
                        name, content, left = session.export(asked["controls"], asked["id"], asked["label"],
                                                             asked["kind"])
                        return self._send(200, "application/octet-stream", content, [
                            ("X-File", name), ("X-Left-Out", json.dumps(left))])
                    if self.path == "/slots":
                        files, has_lks = session.pick(asked["picks"])
                        return self._json({"files": [str(f) for f in files], "lks": has_lks})
                return self._send(404, "text/plain", b"no such thing")
            except (EditError, looks.LookError, KeyError, ValueError, IndexError, TypeError, OSError) as e:
                return self._json({"error": str(e)}, 400)

    return ThreadingHTTPServer(("127.0.0.1", port), Handler)
