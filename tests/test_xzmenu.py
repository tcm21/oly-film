"""plugin/xzlook/menu.c, the rows in the XZ-1's Picture Mode pages, in the GDB simulator with the camera's own menu code around
it (tests/sim/xzmenu/): cut from the stock image, so it skips without that."""

import re
import shutil
import subprocess

from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain
from test_xz1_image import COPY_END, STOCK, needs_stock

from olyfw import cameras, container, plugin

XZLOOK = ROOT / "plugin" / "xzlook"
ARCH = plugin.arch_dir("xz1")
# what the harness calls (entry.S), docs/notes/xz1/11-menu-map.md
CAMERA = {"find": 0x6F12C6A2, "page": 0x6F13058B, "open": 0x6F12F823, "keep": 0x6F12C783, "restore": 0x6F12C7BF, "step": 0x6F130015, "move": 0x6F13087C,
          "rows": 0x6F0EEF8C, "values": 0x6F0EFFD9, "label": 0x6F0CBED8}
HOOKS = ("menu_item_find", "menu_name_find", "gui_label_text")


@needs_toolchain
@needs_stock
def test_the_rows_in_the_cameras_menu(tmp_path):
    source = tmp_path / "xzmenu"
    source.mkdir()
    for name in ("menu.c", "menu.h"):
        shutil.copy(XZLOOK / name, source)
    shutil.copy(SIM / "xzmenu" / "harness.c", source)
    base = cameras.load("xz1").base
    main = tmp_path / "main.bin"
    main.write_bytes(container.unpack(STOCK.read_bytes()).blocks[0].body[: COPY_END - base])
    (source / "entry.S").write_text((SIM / "xzmenu" / "entry.S").read_text().replace("main.bin\"", f"{main}\""))
    (source / "plugin.toml").write_text(f"hooks = {list(HOOKS)}\n".replace("'", '"'))
    elf = plugin.link(source, tmp_path / "out", TOOLCHAIN, plugin.target(ARCH), arch=ARCH, extra_ldflags=(
        "-Wl,-e,_sim_start", "-Wl,--no-gc-sections", "-Wl,--orphan-handling=place", "-Wl,--wrap=oly_hook_install",
        f"-Wl,--section-start=.fw.main=0x{base:x}", *(f"-Wl,--defsym=camera_{n}=0x{a:x}" for n, a in CAMERA.items())))
    run = subprocess.run([TOOLCHAIN.tool("run"), "--memory-region", "0x6ec00000,0xb00000",
                          "--memory-region", "0x60600000,0x800000", str(elf)],
                         check=False, capture_output=True, text=True, timeout=60)
    assert run.returncode == 0, f"check {run.returncode} (sim/xzmenu/harness.c)\n{run.stdout}{run.stderr}"


def test_the_menus_looks_are_the_ones_named():
    ids = re.findall(r'^\t"(\w+)",$', (ROOT / "plugin" / "filmlook" / "film_looks.h").read_text()
                     .split("main_film_ids", 1)[1].split("};")[0], re.M)
    picks = re.findall(r"^XL_SLOT\((\d+), (\d+)\);\s*/\* (\w+) \*/", (XZLOOK / "main.c").read_text(), re.M)
    assert [int(n) for n, _, _ in picks] == list(range(1, 12))
    assert [ids[int(look)] for _, look, _ in picks] == [name for _, _, name in picks]
    assert {"Portra400", "ReggiePortra", "TealOrange"} <= {name for _, _, name in picks}  # the defaults of the modes
