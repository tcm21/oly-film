"""Does a built plugin loop, or call something unknown, while interrupts are off?

Everything else on the camera waits meanwhile. Camera test 67 froze with a plugin that drew text with
interrupts off (the likely cause, not proven), and the simulator has no interrupts to miss. On the
linked ELF, `check` follows the code from each place that turns interrupts off (`irq_disable_all`,
`irq_mask`, a write to PSW) to where they are put back, into the functions called there, and notes:

- a loop: its length cannot be told, so look at it;
- a call into the firmware or through a pointer: it may loop or wait.

Those looked at are named, with the reason, in `[irq_off]` `allowed`: in target.toml for the runtime
(every plugin) and in plugin.toml for the plugin's own. A loop goes by the function it is in, a
firmware function by its firmware.toml name. `plugin.build` prints the others, which the tests
(test_irqoff.py) refuse.

Not seen: code the firmware itself calls with interrupts off, and recursion.

The idea is check T1 of nsud-dev's preflash-mn103; written new, nothing copied.
"""

import re
import subprocess
import tomllib
from bisect import bisect_right
from pathlib import Path

from . import isa
from .isa import Insn
from .toolchain import Toolchain

_OFF = {"irq_disable_all", "irq_mask"}
_RESTORE = "irq_mask_restore"
_HARMLESS = {"psw_get"}
_CONDITIONAL = set("beq bne bgt bge ble blt bhi bcc bls bcs bvc bvs bnc bns".split())
_LOOP = set("leq lne lgt lge lle llt lhi lcc lls lcs".split())
_LEAVE = {"ret", "retf", "rets", "rti"}
_TARGET = re.compile(r"\t(?:0x)?([0-9a-f]+)(?: <([^>+]*)[^>]*>)?")


class _Code:
    def __init__(self, insns: list[Insn], names: dict[int, str]):
        self.at = {i.address: i for i in insns}
        self.starts = sorted(names)
        self.names = names
        self.loop_start: dict[int, int] = {}  # of each Lcc: what follows the setlb before it
        start = None
        for i in insns:
            if i.text == "setlb":
                start = i.address + len(i.raw)
            elif i.text.split()[0] in _LOOP | {"lra"} and start is not None:
                self.loop_start[i.address] = start

    def function(self, address: int) -> str:
        n = bisect_right(self.starts, address)
        return self.names[self.starts[n - 1]] if n else f"{address:08x}"


def _firmware(name: str) -> str | None:
    """The firmware.toml name of a thunk (fw_x) or of the firmware's own address (fw_addr_x)."""
    m = re.match(r"_?fw_(?:addr_)?(\w+)$", name)
    return m[1] if m else None


def _psw(text: str, off: bool, base: bool) -> bool:
    """Interrupts off after an instruction, for the ones that write PSW."""
    if not text.endswith(",psw"):
        return off
    if text.startswith("and"):
        return True
    return base  # mov dn,psw or or imm,psw: back to what it was


def _walk(code: _Code, entry: int, base: bool, calls: set[int], found: dict[int, tuple[str, str]]) -> None:
    """One function from `entry`, interrupts off there if `base`. Adds the functions it calls with
    interrupts off to `calls`, and to `found` address -> (name to allow, what)."""

    def step(address: int, off: bool) -> list[tuple[int, bool]]:
        i = code.at[address]
        name, after = i.text.split()[0], address + len(i.raw)
        m = _TARGET.search(i.text)
        target, label = (int(m[1], 16), m[2] or "") if m else (None, "")
        if name in _LEAVE:
            return []
        if name in _LOOP or name == "lra":
            back = [(code.loop_start[address], off)] if address in code.loop_start else []
            return back + ([(after, off)] if name != "lra" else [])
        if name in _CONDITIONAL:
            return [(target, off), (after, off)]
        if name not in ("call", "calls", "jmp", "bra"):
            return [(after, _psw(i.text, off, base))]
        goes_on = name in ("call", "calls")
        fw = _firmware(label)
        if fw in _OFF:
            off = True
        elif fw == _RESTORE:
            off = base
        elif fw in _HARMLESS:
            pass
        elif target is None or fw or target not in code.at:
            if off:
                what = f"calls the firmware's {fw}" if fw else "calls through a pointer" if target is None \
                    else f"calls {target:08x}"
                found[address] = (fw or code.function(address), what)
        elif goes_on:
            if off:
                calls.add(target)
        else:
            return [(target, off)]
        return [(after, off)] if goes_on else []

    edges, todo = {}, [(entry, base)]
    while todo:
        node = todo.pop()
        if node not in edges:
            edges[node] = [to for to in step(*node) if to[0] in code.at]
            todo += edges[node]
    for head in _loops({n: [t for t in to if t[1]] for n, to in edges.items() if n[1]}):
        found[head[0]] = (code.function(head[0]), "a loop")


def _loops(edges: dict) -> set:
    """Where the loops of a graph start: depth first, an edge back to a node still on the path closes one."""
    heads, done = set(), set()
    for first in edges:
        if first in done:
            continue
        path, stack = {first}, [(first, iter(edges[first]))]
        while stack:
            node, rest = stack[-1]
            to = next(rest, None)
            if to is None:
                stack.pop()
                path.discard(node)
                done.add(node)
            elif to in path:
                heads.add(to)
            elif to not in done:
                path.add(to)
                stack.append((to, iter(edges[to])))
    return heads


def check(insns: list[Insn], names: dict[int, str], allowed: set[str]) -> list[str]:
    """Notes, see above. `names`: the functions by address."""
    code = _Code(insns, names)
    found: dict[int, tuple[str, str]] = {}
    calls: set[int] = set()
    for entry in names:
        if entry in code.at and _firmware(names[entry]) is None:
            _walk(code, entry, False, calls, found)
    walked: set[int] = set()
    while todo := calls - walked:
        for entry in todo:
            _walk(code, entry, True, calls, found)
        walked |= todo
    return [f"{at:08x}: {what} with interrupts off, in {code.function(at)}"
            for at, (name, what) in sorted(found.items()) if name not in allowed]


def functions(elf: Path, tc: Toolchain) -> dict[int, str]:
    listing = subprocess.run([tc.tool("nm"), str(elf)], check=True, capture_output=True, text=True).stdout
    rows = re.findall(r"^([0-9a-f]+) [tT] _(\S+)$", listing, re.M)
    return {int(address, 16): name.split(".")[0] for address, name in rows}  # x.part.0: a piece of x


def allowed(*files: Path) -> set[str]:
    return {name for f in files
            for name in tomllib.loads(f.read_text(encoding="utf-8")).get("irq_off", {}).get("allowed", [])}


def check_elf(elf: Path, plugin_dir: Path, arch: Path, tc: Toolchain) -> list[str]:
    return check(isa.of_elf(elf, tc), functions(elf, tc),
                 allowed(arch / "target.toml", plugin_dir / "plugin.toml"))
