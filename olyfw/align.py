"""Does a built plugin read or write a word or halfword at an address that is not a multiple of its size?

On the camera's CPU family such an access is reported to trap (nsud-dev's olympus-firmware-notes, on
later bodies; not tried on the E-P2, but its own code avoids it: docs/notes/ep2/01). The simulator
just does it, so its tests cannot tell. On the linked ELF, `check` follows each register's remainder
modulo 4 through straight code (constants, SP, copies, adds, shifts) and gives:

- an error for an access whose address is certainly not aligned;
- a note for one with an unknown base and an offset that is not a multiple of the size: wrong if the
  base is aligned, as a pointer to a struct is.

`plugin.build` stops on the first and prints the second, which the tests (test_align.py) refuse.

GCC itself splits an access it can see is misaligned into bytes, so this is for assembly and for casts
that hide the address from it. Not seen: a misaligned pointer that comes from memory, an argument or
a computed index.

The idea is check A3 of nsud-dev's preflash-mn103; written new, nothing copied.
"""

import re

from .isa import Insn

SIZES = {"mov": 4, "movhu": 2, "movh": 2}
_BRANCHES = set("beq bne bgt bge ble blt bhi bcc bls bcs bvc bvs bnc bns bra jmp call calls".split())
_NO_RESULT = {"cmp", "btst"}
_ENDS = {"bra", "jmp", "ret", "retf", "rets", "rti", "setlb"}  # what follows is reached from elsewhere
_REG = re.compile(r"[da][0-3]$")
_NUMBER = re.compile(r"(-?)(0x)?([0-9a-f]+)( <[^>]*>)?$")


def _number(text: str) -> int | None:
    """The value of an operand; objdump writes an address with a symbol as bare hex."""
    m = _NUMBER.match(text)
    if not m or not (m[2] or m[4] or m[3].isdecimal()):
        return None
    value = int(m[3], 16 if m[2] or m[4] else 10)
    return -value if m[1] else value


def _operands(text: str) -> tuple[str, list[str]]:
    name, _, rest = text.partition("\t")
    # commas outside brackets
    return name.strip(), [p.strip() for p in re.split(r",(?![^(\[]*[)\]])", rest)] if rest else []


def _target(insn: Insn) -> int | None:
    name, ops = _operands(insn.text)
    m = re.match(r"(?:0x)?([0-9a-f]+)\b", ops[0]) if name in _BRANCHES and ops else None
    return int(m[1], 16) if m else None


def _value(text: str, regs: dict[str, int]) -> int | None:
    """Remainder modulo 4 of an operand, None if unknown."""
    if text == "sp":
        return 0  # every frame is a multiple of 4: checked in `check`
    if _REG.match(text):
        return regs.get(text)
    number = _number(text)
    return None if number is None else number % 4


def _step(name: str, ops: list[str], regs: dict[str, int]) -> None:
    """The registers after an instruction."""
    if name in _ENDS:
        regs.clear()
    elif name in ("call", "calls"):
        for r in ("d0", "d1", "a0", "a1"):  # the callee keeps the others
            regs.pop(r, None)
    elif name == "movm":
        for r in re.findall(r"[da][0-3]|other", ops[-1]):
            regs.pop(r, None)
        if "other" in ops[-1]:
            regs.clear()
    elif ops and _REG.match(ops[-1]) and name not in _NO_RESULT:
        dst, new = ops[-1], None
        old = regs.pop(dst, None)
        src = _value(ops[0], regs | ({dst: old} if old is not None else {}))
        if name == "mov":
            new = src
        elif name == "add" and None not in (src, old):
            new = (old + src) % 4
        elif name == "sub" and None not in (src, old):
            new = (old - src) % 4
        elif name == "inc" and old is not None:
            new = (old + 1) % 4
        elif name == "inc4":
            new = old
        elif name in ("clr", "asl2") or name == "asl" and (_number(ops[0]) or 0) >= 2:
            new = 0
        if new is not None:
            regs[dst] = new


def check(insns: list[Insn]) -> tuple[list[str], list[str]]:
    """(errors, notes), see above."""
    errors, notes = [], []
    entered = {_target(i) for i in insns}
    regs: dict[str, int] = {}
    end = None
    for i in insns:
        if i.address != end or i.address in entered:
            regs.clear()
        end = i.address + len(i.raw)
        name, ops = _operands(i.text)
        where = f"{i.address:08x}: {i.text.replace(chr(9), ' ')}"
        if name == "add" and ops[-1] == "sp" and (_number(ops[0]) or 0) % 4:
            errors.append(f"{where}: SP is no longer a multiple of 4")
        for op in ops if name in SIZES else []:
            if op[0] != "(":
                continue
            parts = [p.strip() for p in op[1:-1].split(",")]
            known = [_value(p, regs) for p in parts]
            size = SIZES[name]
            if None not in known:
                if sum(known) % size:
                    errors.append(f"{where}: {size} bytes at an address not a multiple of {size}")
            elif any((_number(p) or 0) % size for p in parts):
                notes.append(f"{where}: {size} bytes at an offset not a multiple of {size}")
        _step(name, ops, regs)
    return errors, notes
