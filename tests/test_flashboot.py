"""The FLASH loader (loader/loader.S, flash.toml): the plugin is in the firmware image and copied to
RAM at boot; C:\\FILMDEV.BIN replaces it. The pinned bytes must be what the source assembles to, and
behave in the GDB simulator (tests/sim/loader/).

Derived from fovea `tests/test_ep2_flashboot.py` (MIT, Josef Gajdusek; see NOTICE.md)."""

import re
import struct
import subprocess
import tomllib
from pathlib import Path

import pytest
from conftest import ROOT, SIM, TOOLCHAIN, needs_toolchain, run_tool

from olyfw import plugin

HARNESS = SIM / "loader"
# The harness files are the E-P2's; for another camera these texts are replaced in a copy of them.
CAMERAS = {
    "ep2": dict(
        flash_copy=0x6F1BF219,  # a --defsym: loader.ld does not define it
        memory=["0x6f100000,0x700000", "0x60400000,0x100000"],  # the image and the harness; fat_mounted at 0x60415CF8
        load=0x6F4F0000, model="E-P2", subs={}),
    "xz1": dict(
        flash_copy=None,  # in loader.ld
        memory=["0x6ec00000,0x1200000", "0x60800000,0x100000"],  # fat_mounted at 0x608AB180
        load=0x6F4C0000, model="XZ-1",
        subs={
            "check.c": [("0x6f4f0000u", "0x6f4c0000u"), ("0xaf4f0000u", "0xaf4c0000u"),
                        ("0x6f52e000u", "0x6f4fe000u"), ("0x6f542aceu", "0x6f0457bdu"),
                        ("STUB_MAX_SIZE 1564u", "STUB_MAX_SIZE 1750u"),
                        ("0x8024fc00u + (LOAD - 0x6f371000u)", "0x80419c00u + (LOAD - 0x6f03b000u)")],
            "harness.S": [("0x60415cf8", "0x608ab180"), ("ret\t[d2,a2,a3],0x58", "ret\t[d2,a2,a3],0x6c")],
            "sim.ld": [("0x6f1bb417", "0x6ed05c28"), ("0x6f542ace", "0x6f0457bd")],
        }),
}


def loader_dir(cam: str) -> Path:
    return ROOT / "cameras" / cam / "loader"


def ld_flags(cam: str) -> list[str]:
    fc = CAMERAS[cam]["flash_copy"]
    return [f"--defsym=flash_copy=0x{fc:x}"] if fc else []


def harness_dir(cam: str, work: Path) -> Path:
    """The harness sources, with the camera's addresses substituted for the E-P2's."""
    if not CAMERAS[cam]["subs"]:
        return HARNESS
    out = work / "harness"
    out.mkdir(exist_ok=True)
    for f in HARNESS.iterdir():
        text = f.read_text(encoding="utf-8")
        for old, new in CAMERAS[cam]["subs"].get(f.name, []):
            assert old in text, (f.name, old)
            text = text.replace(old, new)
        (out / f.name).write_text(text, encoding="utf-8", newline="\n")
    return out
# The harness's caller frame after the hooked CALL: ret [d2],8
HOOK_TAIL_RET = bytes.fromhex("df 80 08")


def pinned(cam: str = "ep2") -> tuple[bytes, bytes]:
    edits = tomllib.loads((loader_dir(cam) / "flash.toml").read_text(encoding="utf-8"))["edit"]
    return tuple(bytes.fromhex(e["replacement"]) for e in edits)


def firmware_symbols(cam: str = "ep2") -> dict[str, int]:
    text = (loader_dir(cam) / "loader.ld").read_text(encoding="utf-8")
    return {name: int(value, 16)
            for name, value in re.findall(r"^(\w+) = (0x[0-9a-f]+);$", text, re.MULTILINE)}


def payload_image(body: bytes, cam: str = "ep2") -> bytes:
    """A FILMFX.BIN around `body`, entered at its first byte."""
    body += bytes(-len(body) % 4)
    return struct.pack("<5I8s", plugin.MAGIC, CAMERAS[cam]["load"], plugin.HEADER_SIZE + len(body),
                       plugin.HEADER_SIZE, plugin.word_sum(body), CAMERAS[cam]["model"].encode("ascii")) + body


def assemble(work: Path, cam: str = "ep2") -> tuple[bytes, bytes]:
    obj, elf = work / "flash.o", work / "flash.elf"
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(loader_dir(cam) / "loader.S")])
    run_tool([TOOLCHAIN.tool("ld"), "-T", str(loader_dir(cam) / "loader.ld"), *ld_flags(cam),
              "--orphan-handling=error", "-o", str(elf), str(obj)])
    out = []
    for name in (".hook", ".text"):
        part = work / f"{name[1:]}.bin"
        run_tool([TOOLCHAIN.tool("objcopy"), "-O", "binary", "-j", name, str(elf), str(part)])
        out.append(part.read_bytes())
    return tuple(out)


STUB_ROOM = {"ep2": 1564, "xz1": 1750}


@needs_toolchain
@pytest.mark.parametrize("cam", CAMERAS)
def test_pinned_bytes_are_the_assembled_source(cam, tmp_path):
    hook, stub = assemble(tmp_path, cam)
    assert (hook, stub) == pinned(cam)
    assert len(stub) <= STUB_ROOM[cam]


@pytest.fixture(scope="module", params=list(CAMERAS))
def sim_objects(request, tmp_path_factory):
    cam = request.param
    work = tmp_path_factory.mktemp("flashboot-" + cam)
    src = harness_dir(cam, work)
    tgt = plugin.target()
    obj, elf, body = work / "payload.o", work / "payload.elf", work / "payload.bin"
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(src / "payload.S")])
    run_tool([TOOLCHAIN.tool("ld"), f"-Ttext=0x{CAMERAS[cam]['load'] + plugin.HEADER_SIZE:x}", "-o", str(elf),
              str(obj)])
    run_tool([TOOLCHAIN.tool("objcopy"), "-O", "binary", "-j", ".text", str(elf), str(body)])
    harness, check = work / "harness.o", work / "check.o"
    run_tool([TOOLCHAIN.tool("as"), "-o", str(harness), str(src / "harness.S")])
    run_tool([TOOLCHAIN.tool("gcc"), *tgt.cflags, "-c", str(src / "check.c"),
              "-o", str(check)])
    return cam, src, body.read_bytes(), [harness, check]


# name: (flash bytes, override file or None, read error, mount during sleep, status, size run)
def scenarios(body: bytes, cam: str = "ep2"):
    flash = payload_image(body, cam)
    dev = payload_image(body + bytes(16), cam)
    n, m = len(flash), len(dev)
    return {
        "no override": (flash, None, 0, 0, 0, n),
        "override": (flash, dev, 0, 0, 0, m),
        "override is not an image": (flash, b"\xee" * 64, 0, 0, 2, 0),
        "override read error": (flash, dev, 0xD0E, 0, 0, n),
        "card mounted late": (flash, None, 0, 500, 0, n),
        "no plugin in the image": (b"\xff" * 64, None, 0, 0, 2, 0),
    }


@needs_toolchain
@pytest.mark.parametrize("name", list(scenarios(bytes(4))))
def test_flash_loader_in_simulator(name, sim_objects, tmp_path):
    cam, src, body, objects = sim_objects
    flash, dev, error, mount_after, status, size = scenarios(body, cam)[name]
    (tmp_path / "flash.bin").write_bytes(flash)
    (tmp_path / "dev.bin").write_bytes(dev or b"")
    values = {
        "mount_after": mount_after,
        "file_present": int(dev is not None),
        "load_error": error,
        "file_len": len(dev or b""),
        "flash_len": len(flash),
        "expect_sleeps_100": mount_after,
        "expect_loaded_tried": 1,
        "expect_purged": 1,
        "expect_status": status,
        "expect_called": int(status == 0),
        "expect_size": size,
    }
    hook, stub = pinned(cam)
    lines = ['\t.section .hook,"ax"',
             "\t.byte " + ",".join(map(str, hook + HOOK_TAIL_RET)),
             '\t.section .stub,"ax"', "\t.byte " + ",".join(map(str, stub)),
             "\t.data", "\t.balign 4"]
    for key, value in values.items():
        lines += [f"\t.global _scn_{key}", f"_scn_{key}:\t.long {value}"]
    for key in ("file", "flash"):
        path = tmp_path / ("dev.bin" if key == "file" else "flash.bin")
        lines += [f"\t.global _scn_{key}", f'_scn_{key}:\t.incbin "{path}"', "\t.balign 4"]
    source, obj, elf = tmp_path / "s.S", tmp_path / "s.o", tmp_path / "sim.elf"
    source.write_text("\n".join([*lines, ""]))
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(source)])
    symbols = firmware_symbols(cam)
    if CAMERAS[cam]["flash_copy"]:
        symbols |= {"flash_copy": CAMERAS[cam]["flash_copy"]}
    run_tool([TOOLCHAIN.tool("ld"), "-T", str(src / "sim.ld"),
          *(f"--section-start=.fw.{s}=0x{a:x}" for s, a in symbols.items()),
          "--orphan-handling=place", "--no-warn-rwx-segments", "-o", str(elf),
          *map(str, objects), str(obj)])
    result = subprocess.run(
        [TOOLCHAIN.tool("run"),
         *(a for r in CAMERAS[cam]["memory"] for a in ("--memory-region", r)), str(elf)],
        check=False, capture_output=True, text=True, timeout=120)
    assert result.returncode == 0, f"exit status {result.returncode}\n{result.stderr}"
