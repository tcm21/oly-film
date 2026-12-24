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
PART_OF = {f"test_{name}.py": part for part, names in PARTS.items() for name in names.split()}


@pytest.hookimpl(tryfirst=True)  # before -m picks
def pytest_collection_modifyitems(items: list[pytest.Item]) -> None:
    for item in items:
        part = "gf1" if item.path.parent.name == "gf1" else PART_OF.get(item.path.name)
        if part is None:
            raise pytest.UsageError(f"{item.path.name} is in no part: add it to PARTS in tests/conftest.py")
        item.add_marker(part)


@cache
def stock_image() -> bytes:
    """The stock E-P2 1.3 image; skips the test when it is absent."""
    if not STOCK.is_file():
        pytest.skip(f"no stock image at {STOCK} (set EP2_STOCK)")
    data = STOCK.read_bytes()
    if hashlib.sha256(data).hexdigest() != image.STOCK_SHA256:
        pytest.fail(f"{STOCK} is not the stock E-P2 1.3 image")
    return data


def plugin_arch(name: str) -> Path:
    """The camera a plugin is checked on: the E-P2, or the XZ-1 if it hooks what only that has."""
    hooks = set(tomllib.loads((ROOT / "plugin" / name / "plugin.toml").read_text())["hooks"])
    for cam in ("ep2", "xz1"):
        arch = plugin.arch_dir(cam)
        if hooks <= {f.name for f in fwapi.load(arch / "firmware.toml").functions if f.hook}:
            return arch
    raise AssertionError(f"no camera has all the hooks of {name}")


def run_tool(cmd: list[str]) -> str:
    result = subprocess.run(cmd, check=False, capture_output=True, text=True)
    assert result.returncode == 0, f"{' '.join(cmd)}\n{result.stdout}{result.stderr}"
    return result.stdout
