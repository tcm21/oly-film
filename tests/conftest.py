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
from functools import cache
from pathlib import Path

import pytest

from olyfw import image, toolchain

ROOT = Path(__file__).resolve().parents[1]
SIM = Path(__file__).resolve().parent / "sim"
TOOLCHAIN = toolchain.find()
needs_toolchain = pytest.mark.skipif(TOOLCHAIN is None, reason="no mn10300-elf toolchain")
STOCK = Path(os.environ.get("EP2_STOCK") or ROOT.parent / "firmware" / "ep2-1.3" / "OLY_E_070_1302_0000_0000.BIN")


@cache
def stock_image() -> bytes:
    """The stock E-P2 1.3 image; skips the test when it is absent."""
    if not STOCK.is_file():
        pytest.skip(f"no stock image at {STOCK} (set EP2_STOCK)")
    data = STOCK.read_bytes()
    if hashlib.sha256(data).hexdigest() != image.STOCK_SHA256:
        pytest.fail(f"{STOCK} is not the stock E-P2 1.3 image")
    return data


def run_tool(cmd: list[str]) -> str:
    result = subprocess.run(cmd, check=False, capture_output=True, text=True)
    assert result.returncode == 0, f"{' '.join(cmd)}\n{result.stdout}{result.stderr}"
    return result.stdout
