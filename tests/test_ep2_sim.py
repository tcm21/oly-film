"""The E-P2 plugin runtime (cameras/ep2/arch) and the film-look plugin in the GDB simulator
(tests/sim/runtime/): the whole-file I/O layer (file.c) on mocks of fat_load_file, fat_save_file and
fat_dir_op that check each request as the firmware reads it, the USB boot
skip and card gate (usb.c), the E-P2 OlyTaskCreate argument order, and the log and cfg libraries
running on top of them. Then plugin/filmlook runs on the same mocks, its hooks (hooks.c) installed
on the curve builders' and the Fn handler's real addresses. test_ep2.c checks the details (exit
status: the lowest failed check, CHECKS below); this file checks the log and cfg text it dumps.

Derived from fovea `tests/test_ep2_sim.py` (MIT, Josef Gajdusek; see NOTICE.md)."""

import re
import subprocess
from pathlib import Path

import pytest
from conftest import SIM, TOOLCHAIN, needs_toolchain

from olyfw import fwapi, plugin

# one process: the simulator run (the `dumps` fixture) is long and shared by all of them
pytestmark = [needs_toolchain, pytest.mark.sim, pytest.mark.xdist_group("ep2sim")]

MOCK_BODY = 0x6EB00000


def region(spec: str) -> tuple[str, str]:
    return ("--memory-region", spec)


MOCKED = [
    "psw_get",
    "irq_disable_all",
    "irq_mask",
    "irq_mask_restore",
    "dcache_purge_all",
    "dbg_puts",
    "sprintf",
    "OlyTaskSleep",
    "OlyTaskCreate",
    "fat_load_file",
    "fat_save_file",
    "fat_dir_op",
    "fat_drive_info",
    "key_state",
    "camera_info_get",
    "camera_info_set",
    "camera_setting_write",
    "fn_release",
    "queue_send",
    "fn_press",
    "nr_build",
    "img_curve_upload",
    "img_curve_build",
    "img_curve_build89",
    "exif_serialize",
    "img_exec",
    "img_block_convert",
]
MEMORY = [
    # The firmware image with the payload and the mocked functions, and its uncached alias.
    ("--memory-alias", "0x6f180000,0x480000,0xaf180000"),
    region("0x6eb00000,0x100000"),  # the mock bodies (MOCK_BODY)
    region("0x6ec00000,0x200000"),  # the simulated card
    region("0x70000000,0x8000"),  # the EXIF writer's record (filmlook)
    region("0x603e0000,0x40000"),  # the power-on factor word, fat_mounted
    region("0x60380000,0x20000"),  # the key driver's mode (keyprobe), the GUI's stack depth, the settings' index
    region("0x603d0000,0x10000"),  # the settings' block (kept.c), up to 0x603e5ff8
    region("0x60450000,0x10000"),  # the UI dispatcher's words (keyprobe), the GUI's screen stack
    region("0xafe00000,0x200000"),  # the menu's text tables and records (filmlook)
    region("0x99200000,0x100"),  # the timer
    region("0x9b610000,0x3000"),  # the curve tables (filmlook)
    region("0xaee00000,0x380000"),  # the GUI layer buffers
    region("0x9be00000,0x400"),  # the display registers (screenprobe)
]
# enum sim_check in test_ep2.c, in order.
CHECKS = [
    "USB boot skipped plugin_main",
    "w + fclose writes the file",
    "r / a of the buffered file read nothing",
    "a reads the file again after another one",
    "missing file: r fails, a creates",
    "names",
    "OLY_FILE_MAX",
    "card not mounted",
    "remove",
    "one open file at a time",
    "empty w file is a delete",
    "failed write",
    "modes",
    "firmware requests",
    "D-cache purge before each firmware file call",
    "log through the file layer",
    "OlyTaskCreate argument order",
    "cfg reads FILMFX.CFG, then the log reads FILMFX.LOG again",
    "a full log is started over",
    "USB cable and power-on factor",
    "plugin/filmlook",
    "display flip wrapper",
    "plugin/keyprobe",
    "plugin/filmlook's panel",
    "plugin/filmlook's look of each picture mode",
    "menu text tables left alone",
    "the name's task",
    "plugin/filmlook's grain",
    "plugin/filmlook's looks from the card",
    "plugin/screenprobe",
    "plugin/rawprobe",
    "plugin/filmlook's name in EXIF",
    "plugin/filmlook with a hook or a task that does not start",
    "interrupts restored",
]


def run_in_simulator(workdir: Path) -> subprocess.CompletedProcess:
    """Link tests/sim/runtime as olyfw links a plugin (runtime, libraries, generated API), with the
    MOCKED firmware functions at their firmware.toml addresses and entry _sim_start, and run it."""
    address = {f.name: f.address for f in fwapi.load(plugin.ARCH / "firmware.toml").functions}
    elf = plugin.link(SIM / "runtime", workdir, TOOLCHAIN, plugin.target(), extra_ldflags=(
        "-Wl,-e,_sim_start",
        "-Wl,--no-gc-sections",
        "-Wl,--orphan-handling=place",
        f"-Wl,--section-start=.mock=0x{MOCK_BODY:x}",
        *(f"-Wl,--section-start=.fw.{n}=0x{address[n]:x}" for n in MOCKED),
    ))
    return subprocess.run([TOOLCHAIN.tool("run"), *(a for r in MEMORY for a in r), str(elf)],
                          check=False, capture_output=True, timeout=120)


@pytest.fixture(scope="module")
def dumps(tmp_path_factory) -> dict[str, str]:
    result = run_in_simulator(tmp_path_factory.mktemp("ep2sim"))
    status = result.returncode
    failed = CHECKS[status - 1] if 0 < status <= len(CHECKS) else "?"
    out = result.stdout.decode("latin-1")
    assert status == 0, (f"exit status {status}: tests/sim/runtime/test_ep2.c, check {status - 1}: "
                         f"{failed}\n{out[-3000:]}{result.stderr.decode('latin-1')}")
    parts = out.split("\n#### ")[1:]
    return dict(p.split("\n", 1) for p in parts)


def test_ep2_runtime_checks_pass(dumps):
    assert set(dumps) == {"log", "filmlook", "filmmenu"}


def test_log_keeps_the_old_text_and_appends_each_flush(dumps):
    lines = dumps["log"].split("\r\n")
    assert lines[0] == "old line"
    boot = [i for i, x in enumerate(lines) if "olyfw log boot" in x]
    value = [i for i, x in enumerate(lines) if x.endswith("value 42 of sim")]
    after = [i for i, x in enumerate(lines) if x.endswith("after cfg")]
    assert len(boot) == len(value) == len(after) == 1
    assert boot[0] < value[0] < after[0]
    # The power-on factor (0 in the simulator) is the boot cause.
    assert lines[boot[0]].endswith("boot cause 00")
    assert re.fullmatch(r"\[ +\d+\.\d{3}\] after cfg", lines[after[0]])


def test_filmlook_logs_the_look_and_the_builds(dumps):
    """plugin/filmlook: Portra 400 (film_looks.h) times the stock matrix on both
    builders. Of the six builds test_ep2.c ran (modes 0, 1, 4, 8, 5, 0), four get the look, one is
    left alone (rows not summing to 0x80) and one because the product passes 0x200."""
    log = dumps["filmlook"]
    for line in [
        "look Portra 400 (Portra400), matrix Q12:",
        "  L 3543 1366 -813",
        "  L 234 3600 262",
        "  L -687 888 3895",
        "  tone: sharp -1 contrast -1 sat 127 nf 127 (127 keeps)",
        "  still used sharp -1 contrast -1 sat 0",
        "  still gradation 0, ucTcp 0, local+29 0",
        "  live stock sharp 1 contrast 2 sat 1",
        "hook img_curve_build install 0, img_curve_build89 install 0",
        "report 1: builds 6 (modes 8/9 builder 1), applied 4",
        "  skipped 1, out of range 1",
        "  modes 0, 1, 4: 2 1 1",
        "  modes 8, 9, other: 1 0 1",
        "  stock 600 -300 -172",
        "  ours 144 36 -52",
        "  ours -16 143 1",
        "  ours -31 -24 183",
        "done: the hooks stay in until power-off",
    ]:
        assert line in log, line


def test_filmlook_follows_the_menu_row(dumps):
    """With the FILM LOOK row in Shooting Menu 1 (screen 1 has 50 states) setting 266 picks a slot's look over
    filmlook.look: Velvia applies on the next build, and 0 leaves the block stock."""
    log = dumps["filmmenu"]
    for line in [
        "menu FILM LOOK row 1",
        "looks offered 8, choices kept 0 (0 none, 1 found, 2 no place)",
        "picture mode 1: look Velvia, grain 0/3, locked 0",
        "picture mode 1: look Off, grain 0/3, locked 0",
        "picture mode 1: look Ortho, grain 0/3, locked 0",
        "menu names written to 2 tables",
        "hook nr_build install 0",
        "hook img_curve_upload install 0",
        "toned 0, slowest",
        "done: the hooks stay in until power-off",
    ]:
        assert line in log, line
    assert "menu FILM LOOK row 0" in dumps["filmlook"]
