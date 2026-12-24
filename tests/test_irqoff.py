"""No loop, and no call that may wait, while interrupts are off (olyfw/irqoff.py), but for those looked at and named
in target.toml and plugin.toml. The simulator cannot tell: it has no interrupts."""

import re

import pytest
from conftest import ROOT, TOOLCHAIN, needs_toolchain, plugin_arch

from olyfw import irqoff, isa, plugin

PLUGINS = sorted(p.parent.name for p in (ROOT / "plugin").glob("*/plugin.toml"))
OFF, ON = "call 9000 <_fw_irq_disable_all>,[],0", "call 9010 <_fw_irq_mask_restore>,[],0"


def notes(*texts: str, allowed: tuple[str, ...] = (), **functions: int) -> list[str]:
    """Of 2-byte instructions from 0x1000 on; `f` is there, others at the addresses given."""
    code = [isa.Insn(0x1000 + 2 * n, bytes(2), t.replace(" ", "\t", 1)) for n, t in enumerate(texts)]
    return irqoff.check(code, {0x1000: "f"} | {at: name for name, at in functions.items()}, set(allowed))


@pytest.mark.parametrize("texts", [
    [OFF, "inc d0", "bne 1002 <.L1>", ON, "rets"],
    ["and 63487,psw", "inc d0", "bne 1002", "mov d1,psw", "rets"],
    ["call 9020 <_fw_irq_mask>,[],0", "bra 1002"],  # never ends
    [OFF, "beq 1008", "inc d0", "bra 1002", ON, "rets"],
    [OFF, "setlb", "inc d0", "lne", ON, "rets"],
])
def test_a_loop_with_interrupts_off_is_noted(texts):
    found = notes(*texts)
    assert len(found) == 1 and "a loop with interrupts off, in f" in found[0]
    assert notes(*texts, allowed=("f",)) == []


@pytest.mark.parametrize("texts", [
    ["inc d0", "bne 1000", OFF, "inc d0", ON, "inc d0", "bne 100a", "rets"],  # before and after
    [OFF, "inc d0", ON, "bne 1000", "rets"],  # back on in every round
    [OFF, "beq 1008", "inc d0", "bra 1008", ON, "rets"],  # no way back
    ["call 9030 <_fw_psw_get>,[],0", OFF, "nop", ON, "rets"],
])
def test_other_loops_are_not(texts):
    assert notes(*texts) == []


def test_a_loop_beside_a_way_that_turns_them_on():
    """Two ways round, one with interrupts on for a while: the other is still a loop with them off."""
    assert len(notes(OFF, "beq 100c", "nop", "bra 1002", "nop", "nop", ON, OFF, "bra 1002")) == 1


def test_what_is_called_is_followed():
    calls = [OFF, "call 1008 <_g>,[],0", ON, "rets", "call 100c <_h>,[],0", "rets", "inc d0", "bne 100c", "rets"]
    assert [n[:8] for n in notes(*calls, g=0x1008, h=0x100C)] == ["0000100c"]
    assert notes("nop", *calls[1:], g=0x1008, h=0x100C) == []  # the same calls with interrupts on
    assert notes(*calls, g=0x1008, h=0x100C, allowed=("h",)) == []


def test_a_restore_in_a_called_function_does_not_turn_them_on():
    texts = [OFF, "call 1008 <_g>,[],0", ON, "rets", OFF, ON, "inc d0", "bne 100c", "rets"]
    assert [n[:8] for n in notes(*texts, g=0x1008)] == ["0000100c"]


@pytest.mark.parametrize("call, what, name", [
    ("call 9040 <_fw_OlyTaskSleep>,[],0", "the firmware's OlyTaskSleep", "OlyTaskSleep"),
    ("jmp 9040 <fw_addr_queue_send+0x5>", "the firmware's queue_send", "queue_send"),
    ("calls (a0)", "through a pointer", "f"),
])
def test_an_unknown_call_with_interrupts_off_is_noted(call, what, name):
    found = notes(OFF, call, ON, "rets")
    assert len(found) == 1 and what in found[0]
    assert notes(OFF, call, ON, "rets", allowed=(name,)) == []
    assert notes("nop", call, "rets") == []


@needs_toolchain
@pytest.mark.parametrize("name", PLUGINS)
def test_every_plugin(name, tmp_path):
    source = ROOT / "plugin" / name
    arch = plugin_arch(name)
    elf = plugin.link(source, tmp_path, TOOLCHAIN, plugin.target(arch), arch=arch)
    assert irqoff.check_elf(elf, source, arch, TOOLCHAIN) == []
    # and it does see them: the runtime's own are there when nothing is allowed
    seen = irqoff.check(isa.of_elf(elf, TOOLCHAIN), irqoff.functions(elf, TOOLCHAIN), set())
    assert any("dcache_purge_all" in n for n in seen)
    if name == "filmlook":  # nothing named that is not needed
        assert {re.search(r"in (\w+)$", n)[1] for n in seen if "a loop" in n} == {"oly_code_patch", "tonecurve_slot"}


@needs_toolchain
def test_the_build_says_so(tmp_path, capsys):
    """As in the build that froze in camera test 67: drawing between irq_save and irq_restore."""
    (tmp_path / "plugin.toml").write_text("hooks = []\n")
    (tmp_path / "main.c").write_text("""#include <oly.h>
static __attribute__((noinline)) void draw(volatile uint8_t *at, uint32_t n)
{
	while (n--)
		*at++ = 0;
}
void plugin_main(uint32_t base, uint32_t size)
{
	uint32_t psw = oly_irq_save();
	draw((volatile uint8_t *)base, size);
	oly_irq_restore(psw);
}
""")
    plugin.build(tmp_path, tmp_path / "out", TOOLCHAIN)
    assert re.search(r"note: .*: a loop with interrupts off, in draw\n", capsys.readouterr().out)
