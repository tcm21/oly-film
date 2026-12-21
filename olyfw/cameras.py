"""Per-camera settings, read from cameras/<id>/camera.toml."""

import tomllib
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CAMERAS = ROOT / "cameras"
DEFAULT = "ep2"


class UnknownCamera(Exception):
    pass


@dataclass(frozen=True)
class Camera:
    id: str
    name: str
    model_code: str
    update_file: str
    plugin: str
    stock_file: str
    stock_folder: str
    stock_sha256: str
    stock_size: int
    base: int
    plugin_load: int | None
    plugin_region: int | None
    known: dict[str, tuple[str, str]] = field(default_factory=dict)

    @property
    def dir(self) -> Path:
        return CAMERAS / self.id

    @property
    def loader_edits(self) -> Path:
        return self.dir / "loader" / "flash.toml"

    @property
    def arch(self) -> Path:
        return self.dir / "arch"


def available() -> list[str]:
    return sorted(p.parent.name for p in CAMERAS.glob("*/camera.toml"))


def load(cam: str = DEFAULT) -> Camera:
    path = CAMERAS / cam / "camera.toml"
    if not path.is_file():
        raise UnknownCamera(f"no camera '{cam}' (have: {', '.join(available()) or 'none'})")
    t = tomllib.loads(path.read_text(encoding="utf-8"))
    s, f = t["stock"], t["firmware"]
    return Camera(t["id"], t["name"], t["model_code"], t["update_file"], t["plugin"],
                  s["file"], s["folder"], s["sha256"], s["size"],
                  f["base"], f.get("plugin_load"), f.get("plugin_region"),
                  {k: (v["sha256"], v["test"]) for k, v in t.get("known", {}).items()})
