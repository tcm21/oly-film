"""Only instructions the camera's CPU has (olyfw/isa.py). The simulator cannot tell: it also runs the AM33
family's, which the camera does not have."""

import re

import pytest
from conftest import ROOT, TOOLCHAIN, needs_toolchain, plugin_arch, run_tool

from olyfw import isa, plugin

PLUGINS = sorted(p.parent.name for p in (ROOT / "plugin").glob("*/plugin.toml"))


def insn(text: str, length: int = 2) -> isa.Insn:
    return isa.Insn(0, bytes(length), text)


@pytest.mark.parametrize("text, length, form", [
    ("mov\t(1867474048,a1),a0", 6, "mov (#,an),an /6"),
    ("mov\td0,(-4,a3)", 3, "mov dn,(#,an) /3"),
    ("mov\t0xa0495706,a0", 6, "mov #,an /6"),
    ("movbu\t(6f4f6e40 <_fep2>),d2", 6, "movbu (#),dn /6"),
    ("mov\td0,(6f4f6e70 <_fep2+0x30>)", 6, "mov dn,(#) /6"),
    ("call\t6f4f0efd <_oly_start>,[d2,a2],12", 7, "call #,[regs],# /7"),
    ("bne\t6f4f002d", 2, "bne # /2"),
    ("bcc\t0x12453", 2, "bcc # /2"),
    ("and\t2047,psw", 4, "and #,psw /4"),
    ("rets", 2, "rets /2"),
])
def test_a_form_keeps_kinds_and_length_only(text, length, form):
    assert insn(text, length).form == form


def test_the_table_is_of_the_whole_firmware():
    forms = isa.load_forms(plugin.ARCH / isa.FORMS)
    assert forms.total() > 700_000 and 200 < len(forms) < 300
    assert not [f for f in forms if re.search(r"\d", f.rsplit(" /", 1)[0].partition(" ")[2])]  # all reduced
    assert not forms["mov (#,an),an /6"]  # so target.toml has to name it


def test_foreign_and_unproven_are_told_apart():
    used = {"rets /2"}
    assert isa.check([insn("rets")], used) == ([], [])
    errors, notes = isa.check([insn("unknown\t0xf90801", 3), insn("udf20\td0,d1"), insn("nop", 1)], used)
    assert len(errors) == 2 and len(notes) == 1 and '"nop /1"' in notes[0]
    assert isa.check([insn("nop", 1)], None) == ([], [])  # a camera without a table
    assert isa.check([], used)[0]


@needs_toolchain
@pytest.mark.parametrize("name", PLUGINS)
def test_every_plugin_uses_what_has_run_on_the_camera(name, tmp_path):
    arch = plugin_arch(name)
    elf = plugin.link(ROOT / "plugin" / name, tmp_path, TOOLCHAIN, plugin.target(arch), arch=arch)
    assert len(isa.of_elf(elf, TOOLCHAIN)) > 500
    assert isa.check_elf(elf, arch, TOOLCHAIN) == ([], [])


@needs_toolchain
@pytest.mark.parametrize("cam", ["ep2", "xz1"])
def test_the_loader_too(cam, tmp_path):
    """Each against its own camera's table. The texts behind the code are left out."""
    obj = tmp_path / "loader.o"
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(ROOT / "cameras" / cam / "loader" / "loader.S")])
    texts = int(re.search(r"^([0-9a-f]+) \w fname$", run_tool([TOOLCHAIN.tool("nm"), str(obj)]), re.M)[1], 16)
    code = [i for i in isa.of_elf(obj, TOOLCHAIN) if i.address < texts]
    assert len(code) > 100
    assert isa.check(code, isa.used_forms(plugin.arch_dir(cam))) == ([], [])


@needs_toolchain
@pytest.mark.parametrize("line", ["mov r0,r1", "mac d0,d1,d2,d3", "sat16 d0,d1", "mov (a0+),d1"])
def test_a_plugin_with_an_am33_instruction_is_not_built(line, tmp_path):
    (tmp_path / "plugin.toml").write_text("hooks = []\n")
    (tmp_path / "main.c").write_text("#include <oly.h>\nvoid am33(void);\n"
                                     "void plugin_main(uint32_t b, uint32_t s) { am33(); }\n")
    # as bytes, so that nothing but the instruction itself gives it away
    asm, obj, raw = tmp_path / "x.s", tmp_path / "x.o", tmp_path / "x.bin"
    asm.write_text(f"\t.am33\n\t{line}\n")
    run_tool([TOOLCHAIN.tool("as"), "-o", str(obj), str(asm)])
    run_tool([TOOLCHAIN.tool("objcopy"), "-O", "binary", "-j", ".text", str(obj), str(raw)])
    asm.unlink()
    code = raw.read_bytes()
    (tmp_path / "am33.S").write_text('\t.section .text.am33,"ax"\n\t.global _am33\n_am33:\n\t.byte '
                                     + ",".join(map(str, code)) + "\n\trets\n")
    with pytest.raises(plugin.BuildError, match="does not have:\n[0-9a-f]+: " + code[:2].hex(" ")):
        plugin.build(tmp_path, tmp_path / "out", TOOLCHAIN)
    assert not (tmp_path / "out" / "FILMFX.BIN").exists()
