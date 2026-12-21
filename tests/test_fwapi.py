"""The firmware API generator (olyfw/fwapi.py): argument placement, thunks, hook declarations and relocation, data declarations, and the E-P2 declarations against the
stock image.

Derived from fovea `tests/test_fwapi.py` (MIT, Josef Gajdusek; see NOTICE.md)."""

from pathlib import Path

import pytest
from conftest import TOOLCHAIN, needs_toolchain, stock_image

from olyfw import container, fwapi, image, plugin

EP2_TOML = plugin.ARCH / "firmware.toml"


def load_toml(tmp_path: Path, text: str) -> fwapi.Api:
    path = tmp_path / "firmware.toml"
    path.write_text(text)
    return fwapi.load(path)


def func(args: list[str], saves=(), frame=4, returns="int") -> fwapi.Function:
    return fwapi._parse_function(
        "f",
        {
            "address": 0x6E600000,
            "saves": list(saves),
            "frame": frame,
            "evidence": "high",
            "returns": returns,
            "args": args,
            "note": "",
        },
    )


def test_classes_are_counted_independently():
    p = fwapi.plan(func(["a void *buf", "d int size", "d int n", "a void *fp"]))
    assert p.regs == {"a0": 0, "d0": 1, "d1": 2, "a1": 3}
    assert p.stack == ()


def test_exhausted_class_goes_to_the_stack_in_parameter_order():
    p = fwapi.plan(
        func(
            [
                "a char *name",
                "a fw_task_entry e",
                "d int mode",
                "d int x",
                "d int prio",
                "d int size",
                "a void *base",
            ]
        )
    )
    assert p.regs == {"a0": 0, "a1": 1, "d0": 2, "d1": 3}
    assert p.stack == (4, 5, 6)


def test_variadic_last_named_goes_to_the_first_stack_slot():
    p = fwapi.plan(func(["d int level", "a const char *fmt", "..."]))
    assert p.regs == {"d0": 0}
    assert p.stack == (1, *range(2, 2 + fwapi.VARIADIC_WORDS))


def test_register_argument_after_stack_argument_is_refused():
    with pytest.raises(fwapi.ApiError, match="follow a stack argument"):
        fwapi.plan(func(["d int a", "d int b", "d int c", "a void *p"]))


@pytest.mark.parametrize(
    ("arg", "match"),
    [
        ("d char *p", "integer class"),
        ("d short x", "integer class"),
        ("a short x", "pointer or 32-bit integer"),
        ("x int y", "cannot parse"),
    ],
)
def test_bad_argument_declarations(arg, match):
    with pytest.raises(fwapi.ApiError, match=match):
        func([arg])


def test_thunk_reads_gcc_stack_arguments_above_its_own_frame():
    asm = fwapi.thunk_asm(
        func(["d int a", "a void *p", "d int b"], saves=["d2"], frame=8)
    )
    assert asm.splitlines()[4:] == [
        "\tadd -4,sp",
        "\tmov d1,a0",
        "\tmov (16,sp),d1",
        "\tcall fw_addr_f,[d2],8",
        "\tret [],4",
    ]


# ---- Hooks ----

RELOCATABLE_SPAN = "42 08 46 0c f1 d0"  # mov d0,(8,sp); mov d1,(12,sp); mov a0,d0


def hooked(args=("d unsigned e",), returns="int", relocate=RELOCATABLE_SPAN, **hook):
    base = {
        "address": 0x6E600000,
        "saves": [],
        "frame": 0x20,
        "evidence": "high",
        "returns": returns,
        "args": list(args),
        "note": "",
        "hook": {"relocate": relocate, "note": "test", **hook},
    }
    return fwapi._parse_function("f", base)


def test_hook_refuses_a_variadic_target():
    with pytest.raises(fwapi.ApiError, match="variadic"):
        hooked(args=["a const char *fmt", "..."])


@pytest.mark.parametrize("relocate", ["42 08", "42 08 46 0c"])
def test_hook_refuses_too_short_a_relocate_span(relocate):
    with pytest.raises(fwapi.ApiError, match="relocate must be"):
        hooked(relocate=relocate)


@needs_toolchain
def test_relocator_refuses_a_span_that_ends_inside_an_instruction(tmp_path):
    # 'fc ac ..' (movhu abs32) is 6 bytes; cut to 5 bytes -> no instruction boundary.
    func = hooked(relocate="42 08 46 0c fc ac be 1a 69")
    with pytest.raises(fwapi.ApiError, match="inside an instruction"):
        fwapi.relocated_instructions(func, TOOLCHAIN.tool("objdump"), tmp_path)


@needs_toolchain
def test_relocator_refuses_control_flow_in_the_span(tmp_path):
    # ui_key_dispatch's entry: mov 0,d1 (5 byte reg), then a conditional branch 'c9 05'.
    func = hooked(relocate="82 aa 00 c9 05")
    with pytest.raises(fwapi.ApiError, match="cannot relocate"):
        fwapi.relocated_instructions(func, TOOLCHAIN.tool("objdump"), tmp_path)


@needs_toolchain
def test_relocator_refuses_a_special_register_operand(tmp_path):
    # mov d1,psw (f2 f7) touches PSW: not position-independent in a trampoline.
    func = hooked(relocate="42 08 46 0c f2 f7")
    with pytest.raises(fwapi.ApiError, match="cannot relocate"):
        fwapi.relocated_instructions(func, TOOLCHAIN.tool("objdump"), tmp_path)


@needs_toolchain
def test_relocator_accepts_the_reviewed_span(tmp_path):
    insns = fwapi.relocated_instructions(hooked(), TOOLCHAIN.tool("objdump"), tmp_path)
    assert insns == ["mov d0,(8,sp)", "mov d1,(12,sp)", "mov a0,d0"]


# ---- Data ----

DATA = """
[data.gui_super]
address = 0x60702278
type = "u8"
evidence = "high"
note = "gui_sm super state"
"""


@pytest.mark.parametrize(
    "edit, match",
    [
        (("[data.gui_super]", "[data.GUI_SUPER]"), "name must be lower case"),
        (("0x60702278", "0x160702278"), "not 32-bit"),
        (('evidence = "high"', 'evidence = "sure"'), "evidence must be one of"),
        (('type = "u8"', 'type = " "'), "type must say"),
        (('note = "gui_sm super state"', ""), "fields must be exactly"),
    ],
)
def test_bad_data_declarations(tmp_path, edit, match):
    with pytest.raises(fwapi.ApiError, match=match):
        load_toml(tmp_path, DATA.replace(*edit))


def test_data_becomes_an_unsigned_address_constant(tmp_path):
    api = load_toml(tmp_path, DATA)
    header = fwapi.header(api, fwapi.select(api))
    assert "/* gui_super, u8, evidence high: gui_sm super state */" in header
    assert "#define FW_GUI_SUPER 0x60702278u" in header


@needs_toolchain
def test_relocator_takes_a_flag_test_whose_branch_stays_behind(tmp_path):
    # The E-P2's img_exec entry: mov a0,a2; mov (0x34,a2),d0; btst 2,d0. The BEQ after it stays in
    # the firmware and reads the flags the trampoline's btst left (jmp keeps them).
    func = hooked(relocate="92 f8 02 34 f8 ec 02")
    assert fwapi.relocated_instructions(func, TOOLCHAIN.tool("objdump"), tmp_path) == [
        "mov a0,a2",
        "mov (52,a2),d0",
        "btst 2,d0",
    ]


# ---- The E-P2 declarations ----


def test_select_hooks_rejects_an_undeclared_target():
    with pytest.raises(fwapi.ApiError, match="no hook declared"):
        fwapi.select(fwapi.load(EP2_TOML), hooks=["dbg_puts"])


def test_declared_relocate_bytes_match_the_stock_image():
    """Every hook's relocate span must be the bytes actually at the entry in the stock firmware."""
    code = container.unpack(stock_image()).blocks[0].body  # main-code-01
    hooked_functions = [f for f in fwapi.load(EP2_TOML).functions if f.hook]
    assert hooked_functions
    for f in hooked_functions:
        off = f.address - image.B
        assert code[off : off + len(f.hook.relocate)] == f.hook.relocate, f.name
