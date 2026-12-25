"""Shared by the tests. Derived from fovea `tests/conftest.py` (MIT, Josef Gajdusek; see NOTICE.md).

The simulator tests need the mn10300-elf toolchain with its GDB simulator (mn10300-elf-run) and the
tests on the stock image need that image; each skips without its requirement (`pytest -rs` says
which). The stock image is read from $EP2_STOCK, or from beside the repository."""

import hashlib
import os

# before numpy loads: its threads fight over the fits' small matrices (8 times the CPU, and slower)
for _name in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_name, "1")

import subprocess
import tomllib
from functools import cache
from pathlib import Path

import pytest

from olyfw import fwapi, image, plugin, toolchain

ROOT = Path(__file__).resolve().parents[1]
SIM = Path(__file__).resolve().parent / "sim"
TOOLCHAIN = toolchain.find()
needs_toolchain = pytest.mark.skipif(TOOLCHAIN is None, reason="no mn10300-elf toolchain")
STOCK = Path(os.environ.get("EP2_STOCK") or ROOT.parent / "firmware" / "ep2-1.3" / "OLY_E_070_1302_0000_0000.BIN")


# The four parts of the suite (`pytest -m looks`); tests/gf1/ is the fourth. Every test file is in exactly one.
PARTS = {
    "looks": "camera chart cube editor fit looks xmp",
    "plugin": "card_files colourprobe ep2_sim filmgrain grain grainmix grainyprobe lookfile memcheck memshot nrskip "
              "osdtext poolprobe preview tonecurve toneprobe toning xzgrain xzlook xzmenu xzsaved",
    "firmware": "align container flashboot fwapi image irqoff isa payload plugin_build xz1_image xz1_loader",
}
# The tests that take longest, longest first. They start first, so that no part ends with one process busy and seven idle.
LONG = ("matrix_stays_within_what_the_camera an_exported_chart_fits every_look_comes_back command_writes_profiles exported_cubes_match "
        "model_matches_the_camera command_writes_a_look_file comes_back_from_its_own_cube "
        "each_setting_of_the_row ep2_sim.py each_strength_gets the_grain_and_the_curve photo_behind_the_dialog five_minutes "
        "check_passes_a_good_image changes_only_the_edits "
        "every_other_text let_in_whole the_same_picture an_image_for_the_card beside_the_film_mode against_panasonics_code").split()
PART_OF = {f"test_{name}.py": part for part, names in PARTS.items() for name in names.split()}


@pytest.hookimpl(tryfirst=True)  # before -m picks
def pytest_collection_modifyitems(items: list[pytest.Item]) -> None:
    for item in items:
        part = "gf1" if item.path.parent.name == "gf1" else PART_OF.get(item.path.name)
        if part is None:
            raise pytest.UsageError(f"{item.path.name} is in no part: add it to PARTS in tests/conftest.py")
        item.add_marker(part)
    items.sort(key=lambda item: next((n for n, name in enumerate(LONG) if name in item.nodeid), len(LONG)))


@cache
def stock_image() -> bytes:
    """The stock E-P2 1.3 image; skips the test when it is absent."""
    if not STOCK.is_file():
        pytest.skip(f"no stock image at {STOCK} (set EP2_STOCK)")
    data = STOCK.read_bytes()
    if hashlib.sha256(data).hexdigest() != image.STOCK_SHA256:
        pytest.fail(f"{STOCK} is not the stock E-P2 1.3 image")
    return data


# made for the XZ-1, though the E-P2 has their hooks too
XZ1_PLUGINS = {"colourprobe", "hello", "memcheck", "poolprobe", "xzgrain", "xzlook"}


def plugin_arch(name: str) -> Path:
    """The camera a plugin is checked on: the XZ-1 for its own, or if it hooks what only that has; else the E-P2."""
    hooks = set(tomllib.loads((ROOT / "plugin" / name / "plugin.toml").read_text())["hooks"])
    for cam in ("xz1",) if name in XZ1_PLUGINS else ("ep2", "xz1"):
        arch = plugin.arch_dir(cam)
        if hooks <= {f.name for f in fwapi.load(arch / "firmware.toml").functions if f.hook}:
            return arch
    raise AssertionError(f"no camera has all the hooks of {name}")


# for the checks that go through every plugin: one process gets all of a plugin's, so that it builds it once
EVERY_PLUGIN = [pytest.param(p.parent.name, marks=pytest.mark.xdist_group(f"built-{p.parent.name}"))
                for p in sorted((ROOT / "plugin").glob("*/plugin.toml"))]


@pytest.fixture(scope="session")
def built(tmp_path_factory):
    """built(name): the ELF of a plugin that `plugin.build` made, so it links, passes the builder's own checks and fits its room."""
    @cache
    def build(name: str) -> Path:
        out = tmp_path_factory.mktemp(name)
        plugin.build(ROOT / "plugin" / name, out, TOOLCHAIN, plugin_arch(name))
        return out / "plugin.elf"
    return build


def run_tool(cmd: list[str]) -> str:
    result = subprocess.run(cmd, check=False, capture_output=True, text=True)
    assert result.returncode == 0, f"{' '.join(cmd)}\n{result.stdout}{result.stderr}"
    return result.stdout
