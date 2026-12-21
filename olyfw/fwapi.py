# Derived from fovea py/fovea/fwapi.py (MIT, Josef Gajdusek; see NOTICE.md), cut down to what the E-P2
# plugins use.
"""Firmware API for C plugins on MN10300 targets: firmware.toml -> C header, GCC->Panasonic thunks,
address symbols.

A thunk is entered with the GCC ABI (args 1-2 in D0/D1,
arg n >= 3 at (4n,SP)), builds the Panasonic call (integer args in D0/D1, pointer args in A0/A1,
the rest from (4,SP) in parameter order) in a frame of its own, and calls the firmware with the
callee's register list and frame size.

Hooks: a function table may carry a `hook` subtable. For each hook a
plugin uses, the generator emits an entry stub (Panasonic CALL-entered -> GCC wrapper), a trampoline
(the relocated entry instructions, then a jump behind them), the `fw_orig_<name>` thunk into the
trampoline and the `oly_hook_<name>` descriptor the runtime installs.

Data: `[data.<name>]` is a firmware address the SDK uses as a value (a global, a table, an MMIO
register, an address-range bound). The header gets it as FW_<NAME>, an unsigned constant.
"""

import dataclasses
import re
import subprocess
import tomllib
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

VARIADIC_WORDS = 8
INT_TYPES = {
    "int",
    "unsigned",
    "unsigned int",
    "long",
    "unsigned long",
    "int32_t",
    "uint32_t",
}
# Pointer-class types without a '*' that the generated header defines.
POINTER_TYPEDEFS = {"fw_task_entry"}
SAVE_REGS = ("d2", "d3", "a2", "a3")
EVIDENCE = {"high", "medium", "low"}
_ARG = re.compile(r"^([ad]) (.*?)\s*\b([A-Za-z_]\w*)$")
_FIELDS = {"address", "saves", "frame", "evidence", "returns", "args", "note"}
_HOOK_FIELDS = {"relocate", "note"}
_DATA_FIELDS = {"address", "type", "evidence", "note"}
_DATA_NAME = re.compile(r"^[a-z][a-z0-9_]*$")
JMP_SIZE = 5  # jmp d32: dc <displacement32>
MAX_RELOCATE = 16  # size of oly_hook.original (oly.h)
# Mnemonics that behave the same at any address, if no special register is an operand. Everything
# else (branches, calls, returns, loops, traps) is refused rather than re-encoded.
RELOCATABLE = {
    "mov", "movbu", "movhu", "movm", "add", "sub", "inc", "inc4", "clr", "extb", "extbu",
    "exth", "exthu", "and", "or", "xor", "not", "asl", "asl2", "asr", "lsr", "cmp", "btst", "nop",
}  # fmt: skip
SPECIAL_REGS = {"psw", "epsw", "mdr", "lir", "lar", "pc", "usp", "ssp", "msp"}
# Snapshot order of the argument registers in the entry stub.
STUB_REGS = ("d0", "d1", "a0", "a1")
STUB_FRAME = 28  # (0) return slot, (4, 8) GCC home slots, (12..24) D0 D1 A0 A1


class ApiError(Exception):
    pass


@dataclass(frozen=True)
class Arg:
    cls: str  # "d" or "a"
    ctype: str
    name: str


@dataclass(frozen=True)
class Hook:
    """Inline hook of a CALL-entered function: JMP_SIZE bytes at the entry become a jmp to the
    stub; `relocate` (whole instructions, at least JMP_SIZE bytes) runs in the trampoline."""

    relocate: bytes
    note: str


@dataclass(frozen=True)
class Function:
    name: str
    address: int
    saves: tuple[str, ...]
    frame: int
    evidence: str
    returns: str
    args: tuple[Arg, ...]
    variadic: bool
    note: str
    hook: Hook | None = None


@dataclass(frozen=True)
class Data:
    """Firmware address used as a value; `type` says what lives there."""

    name: str
    address: int
    type: str
    evidence: str
    note: str

    @property
    def macro(self) -> str:
        return f"FW_{self.name.upper()}"


@dataclass(frozen=True)
class Api:
    functions: list[Function]
    data: dict[str, Data]


def _parse_arg(func: str, text: str) -> Arg:
    m = _ARG.match(text)
    if not m:
        raise ApiError(f"{func}: cannot parse argument {text!r}")
    cls, ctype, name = m.groups()
    if cls == "d" and ctype not in INT_TYPES:
        raise ApiError(
            f"{func}: {name}: integer class needs a 32-bit integer type, not {ctype!r}"
        )
    # Address registers also carry plain integers.
    if cls == "a" and not _is_pointer(ctype) and ctype not in INT_TYPES:
        raise ApiError(
            f"{func}: {name}: pointer class needs a pointer or 32-bit integer type, not {ctype!r}"
        )
    return Arg(cls, ctype, name)


def _is_pointer(ctype: str) -> bool:
    return "*" in ctype or ctype in POINTER_TYPEDEFS


def _check_scalar_return(where: str, returns: str) -> None:
    if returns != "void" and returns not in INT_TYPES and not _is_pointer(returns):
        raise ApiError(f"{where}: return type {returns!r} not supported")


def _parse_hook(func: Function, d: dict) -> Hook:
    name = func.name
    if set(d) != _HOOK_FIELDS:
        raise ApiError(
            f"{name}.hook: fields must be exactly {sorted(_HOOK_FIELDS)}, got {sorted(d)}"
        )
    relocate = bytes.fromhex(d["relocate"])
    if not JMP_SIZE <= len(relocate) <= MAX_RELOCATE:
        raise ApiError(
            f"{name}.hook: relocate must be {JMP_SIZE}..{MAX_RELOCATE} bytes, got {len(relocate)}"
        )
    if func.variadic:
        raise ApiError(f"{name}.hook: variadic functions cannot be hooked")
    _check_scalar_return(f"{name}.hook", func.returns)
    plan(func)
    return Hook(relocate, d["note"])


def _check_fields(name: str, d: dict, fields: set[str]) -> None:
    if set(d) != fields:
        raise ApiError(
            f"{name}: fields must be exactly {sorted(fields)}, got {sorted(d)}"
        )


def _parse_function(name: str, d: dict) -> Function:
    d = dict(d)
    hook = d.pop("hook", None)
    _check_fields(name, d, _FIELDS)
    if not set(d["saves"]) <= set(SAVE_REGS):
        raise ApiError(f"{name}: saves must be a subset of {SAVE_REGS}")
    if not 0 <= d["frame"] <= 0xFF:
        raise ApiError(f"{name}: frame 0x{d['frame']:x} does not fit the CALL imm8")
    saves = tuple(r for r in SAVE_REGS if r in d["saves"])  # in CALL order
    if d["evidence"] not in EVIDENCE:
        raise ApiError(f"{name}: evidence must be one of {sorted(EVIDENCE)}")
    texts = list(d["args"])
    variadic = bool(texts) and texts[-1] == "..."
    if variadic:
        texts.pop()
        if not texts:
            raise ApiError(f"{name}: a variadic function needs a named argument")
    func = Function(
        name,
        d["address"],
        saves,
        d["frame"],
        d["evidence"],
        d["returns"],
        tuple(_parse_arg(name, t) for t in texts),
        variadic,
        d["note"],
    )
    if hook is None:
        return func
    return dataclasses.replace(func, hook=_parse_hook(func, hook))


def _parse_data(name: str, d: dict) -> Data:
    where = f"data.{name}"
    _check_fields(where, d, _DATA_FIELDS)
    if not _DATA_NAME.match(name):
        raise ApiError(
            f"{where}: name must be lower case [a-z0-9_] (it becomes FW_<NAME>)"
        )
    if not 0 <= d["address"] <= 0xFFFFFFFF:
        raise ApiError(f"{where}: address 0x{d['address']:X} is not 32-bit")
    if d["evidence"] not in EVIDENCE:
        raise ApiError(f"{where}: evidence must be one of {sorted(EVIDENCE)}")
    if not d["type"].strip():
        raise ApiError(f"{where}: type must say what lives at the address")
    return Data(name, d["address"], d["type"], d["evidence"], d["note"])


def load(path: Path) -> Api:
    with path.open("rb") as f:
        doc = tomllib.load(f)
    data = {n: _parse_data(n, d) for n, d in doc.pop("data", {}).items()}
    functions = [_parse_function(name, d) for name, d in doc.items()]
    return Api(functions, data)


@dataclass(frozen=True)
class Plan:
    """Panasonic placement of the GCC arguments, by GCC argument index."""

    regs: dict[str, int]  # firmware register -> GCC argument index
    stack: tuple[int, ...]  # firmware stack slot k = (4+4k,SP) -> GCC argument index


def plan(func: Function) -> Plan:
    free = {"d": ["d0", "d1"], "a": ["a0", "a1"]}
    regs: dict[str, int] = {}
    stack: list[int] = []
    last = len(func.args) - 1
    for i, arg in enumerate(func.args):
        if func.variadic and i == last:
            stack.append(i)
            continue
        if stack and free[arg.cls]:
            # Seen only with the class exhausted; a register argument after a stack argument has
            # not been characterised.
            raise ApiError(
                f"{func.name}: {arg.name} would follow a stack argument in a register"
            )
        if free[arg.cls]:
            regs[free[arg.cls].pop(0)] = i
        else:
            stack.append(i)
    if func.variadic:
        stack += range(len(func.args), len(func.args) + VARIADIC_WORDS)
    return Plan(regs, tuple(stack))


def _gcc_source(index: int, frame: int) -> str:
    """Location of GCC argument `index` after the thunk's `add -frame,sp`."""
    if index < 2:
        return f"d{index}"
    return f"({4 * (index + 1) + frame},sp)"


def thunk_asm(func: Function) -> str:
    return (
        "\n".join(
            [
                f"/* {func.name} 0x{func.address:08X} */",
                f'\t.section .text.fw_{func.name},"ax"',
                *_thunk_body(func, f"fw_{func.name}", f"fw_addr_{func.name}"),
            ]
        )
        + "\n"
    )


def _marshal(func: Function, frame: int) -> list[str]:
    """Moves func's GCC arguments to their Panasonic places below the caller's `add -frame,sp`."""
    p = plan(func)
    lines = []
    # Stack slots first (A0 is free as scratch), then A0/A1 (D0/D1 still hold GCC args 1-2), then
    # D0 before D1: D0's source index is always lower than D1's, so D0 never overwrites D1's source.
    for slot, index in enumerate(p.stack):
        src = _gcc_source(index, frame)
        if src.startswith("("):
            lines += [f"\tmov {src},a0", f"\tmov a0,({4 + 4 * slot},sp)"]
        else:
            lines.append(f"\tmov {src},({4 + 4 * slot},sp)")
    for reg in ("a0", "a1", "d0", "d1"):
        if reg in p.regs and _gcc_source(p.regs[reg], frame) != reg:
            lines.append(f"\tmov {_gcc_source(p.regs[reg], frame)},{reg}")
    return lines


def _thunk_body(func: Function, symbol: str, callee: str) -> list[str]:
    """GCC-entered `symbol` that calls `callee` with the Panasonic placement of func's arguments."""
    frame = 4 + 4 * len(plan(func).stack)
    return [
        f"\t.global _{symbol}",
        f"_{symbol}:",
        f"\tadd -{frame},sp",
        *_marshal(func, frame),
        f"\tcall {callee},[{','.join(func.saves)}],{func.frame}",
        f"\tret [],{frame}",
    ]


def _returns(func: Function) -> str:
    return func.returns if func.returns.endswith("*") else func.returns + " "


def _signature(func: Function, cname: str) -> str:
    params = [
        f"{a.ctype} {a.name}" if not a.ctype.endswith("*") else f"{a.ctype}{a.name}"
        for a in func.args
    ]
    if func.variadic:
        params.append("...")
    return f"{_returns(func)}{cname}({', '.join(params) or 'void'})"


def prototype(func: Function) -> str:
    return _signature(func, f"fw_{func.name}") + ";"


# Arguments counted by the guard of a variadic call; more is not a plausible call.
NARGS_MAX = 32
NARGS = [
    f"/* The number of arguments, 1 to {NARGS_MAX}: the variadic call guards. */",
    "#define __OLY_FW_NARGS_PICK("
    + ", ".join(f"_{i}" for i in range(1, NARGS_MAX + 1))
    + ", n, ...) n",
    "#define __OLY_FW_NARGS(...) \\",
    "\t__OLY_FW_NARGS_PICK(__VA_ARGS__, "
    + ", ".join(str(i) for i in range(NARGS_MAX, 0, -1))
    + ")",
    "",
]


def variadic_guard(func: Function) -> list[str]:
    """A macro of the function's name that refuses a call with more than VARIADIC_WORDS variadic
    words at compile time; inside it the name is not expanded again and calls the thunk."""
    n = f"fw_{func.name}"
    return [
        f"#define {n}(...) ({{ \\",
        f"\t_Static_assert(__OLY_FW_NARGS(__VA_ARGS__) - {len(func.args)} <= {VARIADIC_WORDS}, \\",
        f'\t\t       "{n}: at most {VARIADIC_WORDS} variadic words (the thunk forwards no more)"); \\',
        f"\t{n}(__VA_ARGS__); \\",
        "})",
    ]


_INSN = re.compile(r"^\s*[0-9a-f]+:\t[0-9a-f ]+\t(\S+)\s*(.*)$")


def relocated_instructions(func: Function, objdump: str, workdir: Path) -> list[str]:
    """Disassembles the hook's relocate bytes; refuses a span that does not end on an instruction
    boundary and every instruction outside RELOCATABLE or with a special register operand."""
    assert func.hook is not None
    path = workdir / f"hook_{func.name}.bin"
    path.write_bytes(func.hook.relocate)
    out = subprocess.run(
        [objdump, "-D", "-b", "binary", "-m", "mn10300", str(path)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    if "out of bounds" in out:
        raise ApiError(f"{func.name}.hook: relocate ends inside an instruction")
    insns = []
    for line in out.splitlines():
        m = _INSN.match(line)
        if not m:
            continue
        mnemonic, operands = m.groups()
        if (
            mnemonic not in RELOCATABLE
            or set(re.findall(r"[a-z]+", operands)) & SPECIAL_REGS
        ):
            raise ApiError(
                f"{func.name}.hook: cannot relocate '{mnemonic} {operands}' (only "
                "instructions without control flow, PC or special registers are relocated)"
            )
        insns.append(f"{mnemonic} {operands}".strip())
    return insns


def select(api: Api, hooks: Sequence[str] = ()) -> list[Function]:
    """The hooked functions a plugin uses (plugin.toml `hooks`)."""
    declared = {f.name: f for f in api.functions if f.hook is not None}
    unknown = [n for n in hooks if n not in declared]
    if unknown:
        raise ApiError(f"no hook declared in firmware.toml for {', '.join(unknown)}")
    return [declared[n] for n in hooks]


def _wrapper_body(func: Function, fn: str) -> str:
    """Body of the C wrapper the entry stub calls with r = the D0 D1 A0 A1 snapshot and s = the
    firmware stack arguments: calls `fn` with func's arguments."""
    p = plan(func)
    where = {i: f"r[{STUB_REGS.index(reg)}]" for reg, i in p.regs.items()}
    where |= {i: f"s[{k}]" for k, i in enumerate(p.stack)}
    args = ", ".join(f"({a.ctype}){where[i]}" for i, a in enumerate(func.args))
    result = "" if func.returns == "void" else "return "
    return f"{{ (void)r; (void)s; {result}{fn}({args}); }}"


def _hook_header(func: Function) -> list[str]:
    n, h = func.name, func.hook
    assert h is not None
    wrap = f"{_returns(func)}oly_hookwrap_{n}(const uint32_t *r, const uint32_t *s)"
    return [
        f"/* Hook {n} 0x{func.address:08X}: {h.note} */",
        f"typedef {_signature(func, f'fw_hook_{n}_fn')};",
        f"{_signature(func, f'fw_orig_{n}')};",
        f"extern struct oly_hook oly_hook_{n};",
        f"#define OLY_HOOK_{n}(fn)" + " \\",
        f"\t{wrap};" + " \\",
        f"\t{wrap} {_wrapper_body(func, 'fn')}" + " \\",
        f"\t_Static_assert(__builtin_types_compatible_p(__typeof__(fn), fw_hook_{n}_fn), \\",
        f'\t\t       #fn ": not the signature of hook {n} (fw_hook_{n}_fn)")',
        "",
    ]


def header(api: Api, hooks: list[Function]) -> str:
    out = [
        "/* Generated by olyfw from firmware.toml; do not edit. */",
        "#ifndef OLY_FW_H",
        "#define OLY_FW_H",
        "",
        "#include <stdint.h>",
        "",
        "/* Task entry: define it with OLY_TASK() from oly.h. */",
        "typedef void (*fw_task_entry)(void);",
        "",
    ]
    if api.data:
        out += [
            "/* Firmware data (firmware.toml [data]): addresses used as values. */",
            "",
        ]
    for d in api.data.values():
        out += [
            f"/* {d.name}, {d.type}, evidence {d.evidence}: {d.note} */",
            f"#define {d.macro} 0x{d.address:08X}u",
            "",
        ]
    if any(f.variadic for f in api.functions):
        out += NARGS
    for f in api.functions:
        out.append(f"/* {f.name} 0x{f.address:08X}, evidence {f.evidence}: {f.note}")
        if f.variadic:
            out.append(
                f"   Forwards at most {VARIADIC_WORDS} 32-bit variadic words; the build refuses more."
            )
        out[-1] += " */"
        out.append(prototype(f))
        if f.variadic:
            out += variadic_guard(f)
        out.append("")
    if hooks:
        out += ["/* Hooks of this plugin (plugin.toml); see OLY_HOOK in oly.h. */"]
        out += ["struct oly_hook;", ""]
    for f in hooks:
        out += _hook_header(f)
    out.append("#endif")
    return "\n".join(out) + "\n"


def thunks(api: Api) -> str:
    return "/* Generated by olyfw from firmware.toml; do not edit. */\n\n" + "\n".join(
        thunk_asm(f) for f in api.functions
    )


def _entry_stub(wrapper: str, saves: tuple[str, ...], frame: int) -> list[str]:
    """Body of a stub entered by a firmware CALL with operands [saves],frame (`calls`: [],0) that
    calls the GCC `wrapper(r, s)` and returns its result with the matching RET. STUB_FRAME bytes
    below the CALL frame: return slot, GCC home slots, then the D0 D1 A0 A1 snapshot `r`."""
    return [
        f"\tadd -{STUB_FRAME},sp",
        *(f"\tmov {r},({12 + 4 * i},sp)" for i, r in enumerate(STUB_REGS)),
        "\tmov sp,a0",
        "\tadd 12,a0",
        "\tmov a0,d0",
        "\tmov sp,a0",
        f"\tadd {STUB_FRAME + frame + 4},a0",  # the caller's (4,SP): stack arguments
        "\tmov a0,d1",
        f"\tcall {wrapper},[],0",
        f"\tadd {STUB_FRAME},sp",
        f"\tret [{','.join(saves)}],{frame}",
    ]


def hook_asm(func: Function) -> str:
    """Entry stub, trampoline, fw_orig_<name> and the oly_hook_<name> descriptor (layout:
    struct oly_hook in oly.h)."""
    n, h = func.name, func.hook
    assert h is not None
    saves = f"[{','.join(func.saves)}],{func.frame}"
    original = h.relocate.ljust(MAX_RELOCATE, b"\0")
    lines = [
        f"/* hook {n} 0x{func.address:08X}, CALL {saves} */",
        f'\t.section .text.oly_hook_{n},"ax"',
        # Entered by the jmp at the entry: the caller's CALL already saved the registers and
        # allocated the frame, which the original RET operands undo at the end.
        f"_oly_hookstub_{n}:",
        *_entry_stub(f"_oly_hookwrap_{n}", func.saves, func.frame),
        # Entered by CALL from fw_orig_<name> with the original operands: a fresh frame.
        f"_oly_hooktramp_{n}:",
        "\t.byte " + ",".join(f"0x{b:02x}" for b in h.relocate),
        f"\tjmp fw_addr_{n}+{len(h.relocate)}",
        *_thunk_body(func, f"fw_orig_{n}", f"_oly_hooktramp_{n}"),
        f'\t.section .data.oly_hook_{n},"aw"',
        "\t.balign 4",
        f"\t.global _oly_hook_{n}",
        f"_oly_hook_{n}:",
        f"\t.long fw_addr_{n}",
        f"\t.long _oly_hookstub_{n}",
        "\t.long 0",
        f"\t.byte {len(h.relocate)}",
        "\t.byte " + ",".join(f"0x{b:02x}" for b in original),
        "\t.balign 4",
    ]
    return "\n".join(lines) + "\n"


def symbols(funcs: list[Function]) -> str:
    """Linker script fragment; the firmware addresses must be link-time symbols."""
    return "/* Generated by olyfw from firmware.toml; do not edit. */\n" + "".join(
        f"fw_addr_{f.name} = 0x{f.address:08X};\n" for f in funcs
    )


def generate(toml: Path, outdir: Path, objdump: str, hooks: Sequence[str] = ()) -> None:
    api = load(toml)
    sel = select(api, hooks)
    outdir.mkdir(parents=True, exist_ok=True)
    for f in sel:
        relocated_instructions(f, objdump, outdir)
    (outdir / "oly_fw.h").write_text(header(api, sel))
    (outdir / "fw_thunks.S").write_text(thunks(api))
    (outdir / "fw_hooks.S").write_text(
        "/* Generated by olyfw from firmware.toml and plugin.toml; do not edit. */\n\n"
        + "\n".join(map(hook_asm, sel))
    )
    (outdir / "fw_symbols.ld").write_text(symbols(api.functions))
