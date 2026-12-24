"""No word or halfword access at an address that is not a multiple of its size (olyfw/align.py). The
simulator cannot tell: it runs one that the camera's CPU may trap on."""

import re

import pytest
from conftest import ROOT, TOOLCHAIN, needs_toolchain, plugin_arch, run_tool

from olyfw import align, isa, plugin

PLUGINS = sorted(p.parent.name for p in (ROOT / "plugin").glob("*/plugin.toml"))


def code(*texts: str) -> list[isa.Insn]:
    """Instructions of 2 bytes from 0x1000 on."""
    return [isa.Insn(0x1000 + 2 * n, bytes(2), t.replace(" ", "\t", 1)) for n, t in enumerate(texts)]


@pytest.mark.parametrize("texts", [
    ["mov d0,(6f4f6e72 <_x+0x2>)"],
    ["movhu (0x8071),d0"],
    ["mov (6,sp),d0"],
    ["add -10,sp"],
    ["mov 0x6f4f0001,a0", "movhu d0,(a0)"],
    ["mov 6f4f0002 <_x>,a0", "mov (4,a0),d1"],
    ["mov 0x6f4f0002,a2", "call 2000 <_f>,[],4", "mov (a2),d0"],  # the callee keeps A2
    ["mov sp,a0", "add 5,a0", "mov a0,a1", "movhu (a1),d0"],
    ["mov 0x6f4f0000,a0", "inc a0", "mov (a0),d0"],
    ["mov 0x6f4f0000,a0", "mov 3,d0", "mov (d0,a0),d1"],
    ["clr d0", "mov 0x6f4f0002,a0", "cmp d0,a0", "mov (d0,a0),d1"],
])
def test_a_misaligned_address_is_an_error(texts):
    errors, notes = align.check(code(*texts))
    assert len(errors) == 1 and not notes


@pytest.mark.parametrize("texts", [
    ["mov d0,(6f4f6e74 <_x+0x4>)", "movhu (0x8072),d0", "movbu (0x8071),d0", "mov (8,sp),d0"],
    ["mov d0,(60417110 <_x>)"],  # hex, though it has no letter
    ["mov 6f4f0002 <_x>,a0", "movhu (a0),d0", "mov (2,a0),d0"],
    ["mov (a0),d0", "mov d0,(4,a1)", "movhu (2,a1),d0", "movbu (3,a1),d0"],  # unknown bases
    ["mov 0x6f4f0002,a0", "call 2000 <_f>,[],4", "mov (a0),d0"],  # A0 is the callee's to change
    ["mov 0x6f4f0002,a0", "bra 0x2000", "mov (a0),d0"],
    ["mov 0x6f4f0002,a0", "nop", "mov (a0),d0", "beq 1004"],  # a branch comes in with another A0
    ["mov 0x6f4f0002,a2", "movm (sp),[d2,a2]", "mov (a2),d0"],
    ["mov 0x6f4f0002,a0", "mov (4,sp),a0", "mov (a0),d0"],
    ["mov 0x6f4f0001,a0", "add d1,a0", "mov (a0),d0"],
    ["mov 0x6f4f0001,d0", "asl2 d0", "mov 0x6f4f0000,a0", "mov (d0,a0),d1"],
])
def test_an_aligned_or_unknown_address_is_not(texts):
    assert align.check(code(*texts)) == ([], [])


def test_an_odd_offset_from_an_unknown_base_is_a_note():
    errors, notes = align.check(code("mov (6,a0),d0", "movhu d0,(3,a1)", "mov (8,a0),d0"))
    assert not errors and [n[:8] for n in notes] == ["00001000", "00001002"]


@needs_toolchain
@pytest.mark.parametrize("name", PLUGINS)
def test_every_plugin_is_aligned(name, tmp_path):
    arch = plugin_arch(name)
    elf = plugin.link(ROOT / "plugin" / name, tmp_path, TOOLCHAIN, plugin.target(arch), arch=arch)
    assert align.check(isa.of_elf(elf, TOOLCHAIN)) == ([], [])


@needs_toolchain
@pytest.mark.parametrize("cam", ["ep2", "xz1"])
def test_the_loader_too(cam, tmp_path):
    obj = tmp_path / "loader.o"
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(ROOT / "cameras" / cam / "loader" / "loader.S")])
    texts = int(re.search(r"^([0-9a-f]+) \w fname$", run_tool([TOOLCHAIN.tool("nm"), str(obj)]), re.M)[1], 16)
    found = [i for i in isa.of_elf(obj, TOOLCHAIN) if i.address < texts]
    assert len(found) > 100 and align.check(found) == ([], [])


@needs_toolchain
@pytest.mark.parametrize("kind, address", [("uint32_t", "0x6F4F0002"), ("uint16_t", "0x6F4F0001")])
def test_a_misaligned_plugin_is_not_built(kind, address, tmp_path):
    """GCC splits an access it can see is misaligned into bytes; the empty asm hides the address from it."""
    (tmp_path / "plugin.toml").write_text("hooks = []\n")
    (tmp_path / "main.c").write_text(f"""#include <oly.h>
void plugin_main(uint32_t base, uint32_t size)
{{
	volatile {kind} *p = (volatile {kind} *){address};
	__asm__ volatile("" : "+a"(p));
	*p = size;
}}
""")
    with pytest.raises(plugin.BuildError, match="misaligned memory accesses:\n[0-9a-f]+: mov"):
        plugin.build(tmp_path, tmp_path / "out", TOOLCHAIN)
    assert not (tmp_path / "out" / "FILMFX.BIN").exists()
