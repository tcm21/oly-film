"""Does a built plugin use only instructions the camera's CPU has?

The compiler and the simulator also know the AM33 family's instructions, which the camera's MN10300
does not have: the simulator would run them and the camera would not. Two checks, on the linked ELF:

1. Every instruction decodes for the base MN10300 (objdump calls an AM33 one "unknown"), and the ELF
   is marked as base MN10300.
2. Every instruction form (mnemonic, kinds of operands, length) is one Olympus's own code uses:
   cameras/<id>/arch/insn-forms.tsv, counted over the functions of the stock firmware; or one a camera
   test has run (target.toml, [isa]).

`plugin.build` stops on the first and prints a note on the second, which the tests (test_isa.py) refuse.

The idea is fovea's `toolchain/isacheck/` (MIT, Josef Gajdusek; see NOTICE.md), which decodes with a
Ghidra module that is not public; here objdump names the forms on both sides, and Ghidra is only
needed to make the table again:

    research/ep2/ghidra/scripts/InsnStarts.java (read-only, tools/ghl.sh) -> insn-starts.txt
    python -m olyfw.isa insn-starts.txt 00.OE-0100.bin 0x6F181420 cameras/ep2/arch/insn-forms.tsv

(in WSL or Linux: it runs objdump; 00.OE-0100.bin is the unpacked main code).
"""

import re
import struct
import subprocess
import sys
import tempfile
import tomllib
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

from . import toolchain
from .toolchain import Toolchain

FORMS = "insn-forms.tsv"  # in cameras/<id>/arch
EF_MACH, MACH_MN10300 = 0x00FF0000, 0x00810000  # ELF e_flags
_LINE = re.compile(r"^\s*([0-9a-f]+):\t([0-9a-f ]+?)\s*\t(.+)$")
_SHAPES = ((re.compile(r"(?:#|\b[0-9a-f]+) <[^>]*>"), "#"), (re.compile(r"\[[^\]]*\]"), "[regs]"),
           (re.compile(r"\b([da])[0-3]\b"), r"\1n"), (re.compile(r"-?\b(?:0x[0-9a-f]+|[0-9]+)\b"), "#"))


@dataclass(frozen=True)
class Insn:
    address: int
    raw: bytes
    text: str

    @property
    def known(self) -> bool:
        name = self.text.split()[0]
        # an AM33 instruction can also land on a "user-defined" code: only the firmware's multiply unit is real
        return name != "unknown" and (not name.startswith("udf") or name in _FIRMWARE_UDF)

    @property
    def form(self) -> str:
        """As "mov (#,an),dn /3": registers by kind, numbers as #, and the length in bytes."""
        name, _, operands = self.text.partition("\t")
        if self.text.split()[0] in _TARGETS:  # a bare hex address
            operands = re.sub(r"^(0x)?[0-9a-f]+\b", "#", operands)
        for pattern, to in _SHAPES:
            operands = pattern.sub(to, operands)
        return f"{name.strip()} {operands.strip()}".strip() + f" /{len(self.raw)}"


_FIRMWARE_UDF = {"udf00", "udf01", "udfu01"}
# branches: a bare hex address follows
_TARGETS = set("bra beq bne bgt bge ble blt bhi bcc bls bcs bvc bvs bnc bns jmp call calls "
               "lra leq lne lgt lge lle llt lhi lcc lls lcs setlb".split())


def _parse(listing: str) -> list[Insn]:
    return [Insn(int(m[1], 16), bytes.fromhex(m[2]), m[3].strip())
            for m in map(_LINE.match, listing.splitlines()) if m]


def _objdump(tc: Toolchain, *args: str) -> list[Insn]:
    return _parse(subprocess.run([tc.tool("objdump"), "-z", "--insn-width=8", *args], check=True,
                                 capture_output=True, text=True).stdout)


def of_elf(elf: Path, tc: Toolchain) -> list[Insn]:
    # -m: the base CPU whatever the ELF says of itself
    return _objdump(tc, "-d", "-m", "mn10300", str(elf))


def of_bytes(code: bytes, tc: Toolchain) -> list[Insn]:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "code.bin"
        path.write_bytes(code)
        return _objdump(tc, "-D", "-b", "binary", "-m", "mn10300", str(path))


def load_forms(path: Path) -> Counter:
    rows = (x.split("\t") for x in path.read_text(encoding="ascii").splitlines() if not x.startswith("#"))
    return Counter({form: int(count) for form, count in rows})


def check(insns: list[Insn], used: set[str] | None) -> tuple[list[str], list[str]]:
    """(errors, notes): the instructions the CPU does not have, and the forms not in `used`, which the CPU
    should have but nothing shows it running. `used` None: no table for this camera, no notes."""
    errors, unseen = [], {}
    if not insns:
        errors.append("no instructions found")
    for i in insns:
        if not i.known:
            errors.append(f"{i.address:08x}: {i.raw.hex(' ')}: not an MN10300 instruction")
        elif used is not None and i.form not in used:
            unseen.setdefault(i.form, []).append(i)
    return errors, [f'"{form}": not used by the stock firmware, {len(x)} here, first at {x[0].address:08x} '
                    f'({x[0].text.replace(chr(9), " ")})' for form, x in unseen.items()]


def used_forms(arch: Path) -> set[str] | None:
    """What has run on the camera: the firmware's forms, and target.toml's [isa] camera_tested."""
    path = arch / FORMS
    if not path.is_file():
        return None
    tested = tomllib.loads((arch / "target.toml").read_text(encoding="utf-8")).get("isa", {})
    return set(load_forms(path)) | set(tested.get("camera_tested", []))


def check_elf(elf: Path, arch: Path, tc: Toolchain) -> tuple[list[str], list[str]]:
    flags = struct.unpack_from("<I", elf.read_bytes(), 0x24)[0]
    errors, notes = check(of_elf(elf, tc), used_forms(arch))
    if flags & EF_MACH != MACH_MN10300:
        errors.insert(0, f"the ELF is marked for another CPU (flags {flags:#x})")
    return errors, notes


def count_forms(starts: str, body: bytes, base: int, tc: Toolchain) -> tuple[Counter, int]:
    """(forms, instructions left out) of the instructions listed in `starts` ("address length" lines).
    Left out: those objdump does not know or gives another length than Ghidra did."""
    places, code = {}, bytearray()
    for line in starts.splitlines():
        address, length = line.split()
        at, n = int(address, 16) - base, int(length)
        places[len(code)] = n
        code += body[at:at + n]
    forms = Counter(i.form for i in of_bytes(bytes(code), tc)
                    if i.known and places.get(i.address) == len(i.raw))
    return forms, len(places) - forms.total()


def main() -> None:
    starts, body, base, out = sys.argv[1:]
    tc = toolchain.find()
    if not tc:
        raise SystemExit("no mn10300-elf toolchain")
    forms, left_out = count_forms(Path(starts).read_text(), Path(body).read_bytes(), int(base, 16), tc)
    text = [f"# Instruction forms in the functions of the stock firmware: form, uses. Made by olyfw/isa.py from "
            f"{forms.total()} instructions ({left_out} left out)."]
    text += [f"{form}\t{n}" for form, n in sorted(forms.items())]
    Path(out).write_text("\n".join(text) + "\n", encoding="ascii", newline="\n")
    print(f"{len(forms)} forms, {forms.total()} instructions, {left_out} left out")


if __name__ == "__main__":
    main()
