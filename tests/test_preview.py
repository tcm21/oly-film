"""plugin/filmlook/preview.c, the picked look on the photo behind RAW Data Edit's dialog: the task's turns in the GDB
simulator (tests/sim/preview/), with stand-ins for the camera's raw frames, JPEG heap, ORF reading, develop and
convert, linked as olyfw links a plugin."""

import shutil
import subprocess

import pytest
from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

FILMLOOK = ROOT / "plugin" / "filmlook"

MOCKED = ("raw_frame_take", "raw_frame_give", "play_file", "play_file_check", "play_number", "raw_load", "image_buffer_add",
          "image_buffer_remove", "raw_develop", "image_turn", "image_convert", "sem_wait", "sem_signal", "jpeg_heap_find", "jpeg_heap_free",
          "camera_info_get", "key_state", "dcache_purge_all", "psw_get", "irq_disable_all", "irq_mask", "irq_mask_restore")

pytestmark = [needs_toolchain, pytest.mark.sim]


def test_the_photo_behind_the_dialog_takes_the_picked_look(tmp_path):
    source = tmp_path / "source"
    source.mkdir()
    for name in ("preview.c", "preview.h", "osdname.h", "osdtext.h"):
        shutil.copy(FILMLOOK / name, source)
    (source / "plugin.toml").write_text("hooks = []\n")
    for name in ("harness.c", "entry.S"):
        shutil.copy(SIM / "preview" / name, source)
    address = {f.name: f.address for f in fwapi.load(plugin.ARCH / "firmware.toml").functions}
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place",
        *(f"-Wl,--section-start=.fw.{n}=0x{address[n]:x}" for n in MOCKED)))
    # the heap and the display's frames also by their cached addresses
    aliases = ("0xaa530000,0x2800000,0x6a530000", "0xade00000,0x1010000,0x6de00000")
    regions = ("0x6f180000,0x580000", "0x603e0000,0x40000", "0x60470000,0x10000", "0x99200000,0x100", "0x9be00000,0x100")
    run = subprocess.run([TOOLCHAIN.tool("run"), *(a for r in aliases for a in ("--memory-alias", r)),
                          *(a for r in regions for a in ("--memory-region", r)), str(elf)],
                         check=False, capture_output=True, text=True, timeout=120)
    assert run.returncode == 0, f"check {run.returncode} (sim/preview/harness.c)\n{run.stdout}{run.stderr}"
