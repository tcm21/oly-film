"""Build a C plugin for a camera (default: the E-P2) into a FILMFX.BIN payload image.

Derived from fovea `py/fovea/plugin.py`, `payload.py` and `sdk.py` (MIT, Josef Gajdusek; see
NOTICE.md), cut down to the one target this repository has: compile flags, file order and link
command are kept as fovea has them, so the same toolchain gives the same bytes.

FILMFX.BIN layout::

    0x00 u32     magic  0x324C4E46 ("FNL2")
    0x04 u32     load   the loader's address (target.toml `load`)
    0x08 u32     size   whole image incl. header, multiple of 4
    0x0C u32     entry  offset of the entry point from load
    0x10 u32     sum    sum (mod 2^32) of the little-endian words in [0x1C, size)
    0x14 char[8] model  camera model, ASCII zero-padded (target.toml `model`)
    0x1C ...            code and data, linked at load + 0x1C
"""

import struct
import subprocess
import tomllib
from dataclasses import dataclass
from pathlib import Path

from . import align, fwapi, irqoff, isa
from .toolchain import Toolchain

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "sdk"
ARCH = ROOT / "cameras" / "ep2" / "arch"  # the default camera


def arch_dir(camera_id: str) -> Path:
    return ROOT / "cameras" / camera_id / "arch"


# Keeps GCC from turning the runtime's copy/clear loops into calls to memcpy/memset themselves.
RUNTIME_CFLAGS = ["-fno-tree-loop-distribute-patterns"]

MAGIC = 0x324C4E46
HEADER_SIZE = 0x1C
_HEADER = struct.Struct("<5I8s")


class BuildError(Exception):
    pass


@dataclass(frozen=True)
class Target:
    model: str
    cflags: list[str]
    elf_machine: int
    load: int
    max_size: int

    @property
    def region_end(self) -> int:
        return self.load + self.max_size


def target(arch: Path = ARCH) -> Target:
    t = tomllib.loads((arch / "target.toml").read_text())
    return Target(t["model"], (arch / t["cflags"]).read_text().split(), t["elf_machine"], t["load"],
                  t["max_size"])


def _run(cmd: list[str]) -> None:
    r = subprocess.run(cmd, check=False, capture_output=True, text=True)
    if r.returncode:
        raise BuildError(f"{' '.join(cmd)}\n{r.stdout}{r.stderr}")


def link(plugin_dir: Path, outdir: Path, tc: Toolchain, tgt: Target,
         extra_ldflags: tuple[str, ...] = (), arch: Path = ARCH) -> Path:
    """`extra_ldflags` come last, so they override: the simulator tests place their mocks with them."""
    config = tomllib.loads((plugin_dir / "plugin.toml").read_text())
    sources = sorted([*plugin_dir.glob("*.c"), *plugin_dir.glob("*.S")])
    gen = outdir / "gen"
    fwapi.generate(arch / "firmware.toml", gen, tc.tool("objdump"), config.get("hooks", []))
    objdir = outdir / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    flags = [
        *tgt.cflags,
        f"-I{SDK / 'include'}",
        f"-I{arch}",
        f"-I{gen}",
        f"-DOLY_LOAD_BASE=0x{tgt.load:X}u",
        f"-DOLY_REGION_END=0x{tgt.region_end:X}u",
    ]
    runtime = [arch / "crt0.S", *sorted(arch.glob("*.c"))]
    lib = sorted((SDK / "lib").glob("*.c"))
    objects = []
    for src in [*runtime, *lib, gen / "fw_thunks.S", gen / "fw_hooks.S", *sources]:
        obj = objdir / f"{src.parent.name}_{src.name}.o"
        extra = RUNTIME_CFLAGS if src in runtime else []
        if src in lib:
            extra = RUNTIME_CFLAGS
        _run([tc.tool("gcc"), *flags, *extra, "-c", str(src), "-o", str(obj)])
        objects.append(obj)
    elf = outdir / "plugin.elf"
    _run([tc.tool("gcc"), *tgt.cflags, "-nostdlib", "-T", str(arch / "link.ld"), "-Wl,--gc-sections",
          "-Wl,--orphan-handling=error", "-Wl,--no-warn-rwx-segments", f"-Wl,-Map={elf.with_suffix('.map')}",
          *extra_ldflags, "-o", str(elf), *map(str, objects), str(gen / "fw_symbols.ld"), "-lgcc"])
    return elf


def word_sum(data: bytes) -> int:
    return sum(struct.unpack(f"<{len(data) // 4}I", data)) & 0xFFFFFFFF


def pack_elf(elf: bytes, tgt: Target) -> bytes:
    """FILMFX.BIN from a plugin ELF linked with link.ld: its PT_LOAD segments after the header."""
    if elf[:4] != b"\x7fELF" or elf[4] != 1 or elf[5] != 1:
        raise BuildError("not a 32-bit little-endian ELF")
    machine = struct.unpack_from("<H", elf, 0x12)[0]
    entry, phoff = struct.unpack_from("<II", elf, 0x18)
    phentsize, phnum = struct.unpack_from("<HH", elf, 0x2A)
    segments = []
    for i in range(phnum):
        p_type, offset, vaddr, _, filesz, memsz = struct.unpack_from("<6I", elf, phoff + i * phentsize)
        if p_type == 1 and memsz:
            segments.append((vaddr, elf[offset:offset + filesz], memsz))
    segments.sort()
    if machine != tgt.elf_machine or not segments or segments[0][0] != tgt.load + HEADER_SIZE:
        raise BuildError(f"ELF is not an {tgt.model} plugin linked at the load address")
    if max(v + m for v, _, m in segments) > tgt.region_end:
        raise BuildError("plugin incl. .bss does not fit the payload region")
    base, body = tgt.load + HEADER_SIZE, bytearray()
    for vaddr, data, _ in segments:
        if vaddr - base < len(body):
            raise BuildError(f"overlapping segments at 0x{vaddr:08x}")
        body += bytes(vaddr - base - len(body)) + data
    body += bytes(-len(body) % 4)
    size = HEADER_SIZE + len(body)
    if size > tgt.max_size or not HEADER_SIZE <= entry - tgt.load < size:
        raise BuildError("image too large or entry point outside the code")
    model = tgt.model.encode("ascii").ljust(8, b"\0")
    return _HEADER.pack(MAGIC, tgt.load, size, entry - tgt.load, word_sum(bytes(body)), model) + bytes(body)


def build(plugin_dir: Path, outdir: Path, tc: Toolchain, arch: Path = ARCH) -> Path:
    """Build `plugin_dir` into `outdir`/FILMFX.BIN (plus plugin.elf/.map, gen/, obj/)."""
    tgt = target(arch)
    image = outdir / "FILMFX.BIN"
    image.unlink(missing_ok=True)
    elf = link(plugin_dir, outdir, tc, tgt, arch=arch)
    errors, notes = isa.check_elf(elf, arch, tc)
    if errors:
        raise BuildError("the plugin has instructions the camera's CPU does not have:\n" + "\n".join(errors))
    errors, offsets = align.check(isa.of_elf(elf, tc))
    if errors:
        raise BuildError("the plugin has misaligned memory accesses:\n" + "\n".join(errors))
    for note in notes + offsets + irqoff.check_elf(elf, plugin_dir, arch, tc):
        print(f"note: {plugin_dir.name}: {note}")
    image.write_bytes(pack_elf(elf.read_bytes(), tgt))
    return image
