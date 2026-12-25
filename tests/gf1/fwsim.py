"""Runs functions of the GF1 firmware in the simulator, with the whole image in memory: Panasonic's, or a patched one.

    fw = Firmware(image)                       # deframed
    fw.kernel()                                # the operating system does not run
    fw.poke(0x74276E8D, 1, 1)                  # run addresses, as in docs/notes/gf1
    fw.spy(0x7BC5CB8A)                         # does not run either: calls to it are noted
    got, calls = fw.call(0x400B175E, d0=3), fw.calls()
    fw.run(tmp_path)                           # now got.d0 and calls are there

Every step is only written down; `run` does them all in one go (tests/sim/gf1fw/). A function that a CALL names starts after its
registers are saved, so the runner makes a CALL with the register list and frame that the image's own calls to it have."""

import re
import shutil
import struct
import subprocess
from collections import Counter
from functools import lru_cache
from pathlib import Path
from typing import NamedTuple

from conftest import SIM, TOOLCHAIN, run_tool

FLASH, RAM = 0x40000000, 0x7BC00000 - 0x510000  # run address of image offset 0: in flash, and in the block copied to RAM at boot
RAM_PART = 0x510000, 0x6AB900
# What the start-up code puts in memory (docs/notes/gf1/README.md): section, run address, image offsets
PARTS = (("flash", FLASH, [(0, 0x800000)]), ("ram", RAM + RAM_PART[0], [RAM_PART]),
         ("settings", 0x74001CB4, [(0x7F0000, 0x7F2000), (0x7F4000, 0x7FC000)]),
         ("data1", 0x741210F0, [(0x4D1D90, 0x4DE014)]), ("data2", 0x74425020, [(0x4DE014, 0x4E62D4)]))
ALIAS = "0x7bc00000,0x400000,0xbbc00000"  # the same memory, past the cache
MEMORY = ("0x40000000,0x800000", "0x74000000,0x500000", "0x71000000,0x3000000", "0x9c000000,0x20000", "0,0x10000",
          "0xb4600000,0x200000")  # the last: the screen's layers, 384 bytes a line
KERNEL = 0x7BCFF9EF, 0x7BD05A69  # the operating system
SEND = 0x7BC470D2  # sends a message to a task: takes a buffer from the kernel, fills and queues it
END, CALL, POKE, PEEK, SPY, LOG = range(6)


class Result:
    d0 = a0 = None


class Memory:
    raw = b""

    def u8(self, at: int = 0) -> int:
        return self.raw[at]

    def s16(self, at: int = 0) -> int:
        return struct.unpack_from("<h", self.raw, at)[0]

    def u32(self, at: int = 0) -> int:
        return struct.unpack_from("<I", self.raw, at)[0]


class Call(NamedTuple):
    """A call to a spied function; `stack` holds four words, whether the function has that many arguments or not."""
    at: int
    d0: int
    d1: int
    a0: int
    a1: int
    stack: tuple


@lru_cache(4)
def frames(image: bytes) -> dict[int, tuple[int, int]]:
    """Register list and frame of every function that a CALL names. The usual ones, as data can look like a CALL."""
    seen: dict[int, Counter] = {}
    for (lo, hi), base in ((0, RAM_PART[0]), FLASH), (RAM_PART, RAM):
        for op, size, form in (b"\xcd", 2, "<h"), (b"\xdd", 4, "<i"):
            for m in re.finditer(op + b"(?=(" + b"." * (size + 2) + b"))", image[lo:hi], re.S):
                regs, frame = m[1][size:]
                if regs & 7 == 0:
                    to = lo + m.start() + base + struct.unpack_from(form, m[1])[0]
                    seen.setdefault(to & 0xFFFFFFFF, Counter())[regs, frame] += 1
    return {to: c.most_common(1)[0][0] for to, c in seen.items()}


class Firmware:
    def __init__(self, image: bytes, own: tuple[int, int] = (0, 0)):
        """`own`: run addresses from, to, of memory in the block copied to RAM that the image's code may write."""
        self.own = own
        self.image, self.frames = image, frames(image)
        self.steps, self.fills, self.spied, self.spies = [], [], set(), 0

    def _step(self, *words: int, data: bytes = b"") -> None:
        self.steps.append(struct.pack(f"<{len(words)}I", *(w & 0xFFFFFFFF for w in words)) + data + bytes(-len(data) % 4))

    def _frame(self, at: int) -> int:
        regs, frame = self.frames.get(at, (0, 0))  # no CALL names it: it is reached through a pointer and saves registers itself
        return regs | frame << 8

    def poke(self, at: int, value: int | bytes, size: int = 0) -> None:
        """Bytes, or a number of `size` bytes."""
        data = value if isinstance(value, bytes) else (value & (1 << 8 * size) - 1).to_bytes(size, "little")
        self._step(POKE, at, len(data), data=data)

    def spy(self, at: int, value: int = 0) -> None:
        """This function no longer runs: it returns `value`, and `calls` lists its calls."""
        self.spies += 1
        assert self.spies <= 512, "run.c has room for 512 of them"
        self.spied.add(at)
        self._step(SPY, at, self._frame(at), value)

    def kernel(self) -> None:
        """The operating system does not run: each of its functions says all is well."""
        for at in sorted(at for at in self.frames if KERNEL[0] <= at < KERNEL[1]):
            self.spy(at)
        self.spy(SEND)

    def call(self, at: int, d0: int = 0, d1: int = 0, a0: int = 0, a1: int = 0, stack: tuple = ()) -> Result:
        self._step(CALL, at, self._frame(at), d0, d1, a0, a1, len(stack), *stack)
        got = Result()

        def fill(raw: bytes, i: int) -> int:
            got.d0, got.a0 = struct.unpack_from("<2I", raw, i)
            return i + 8
        self.fills.append(fill)
        return got

    def peek(self, at: int, size: int) -> Memory:
        self._step(PEEK, at, size)
        got = Memory()

        def fill(raw: bytes, i: int) -> int:
            got.raw = raw[i:i + size]
            return i + size
        self.fills.append(fill)
        return got

    def calls(self) -> list[Call]:
        """The calls to spied functions since the last time."""
        self._step(LOG)
        got = []

        def fill(raw: bytes, i: int) -> int:
            n = struct.unpack_from("<I", raw, i)[0]
            got.extend(Call(*w[:5], w[5:]) for w in struct.iter_unpack("<9I", raw[i + 4:i + 4 + 4 * n]))
            return i + 4 + 4 * n
        self.fills.append(fill)
        return got

    def run(self, tmp_path: Path, timeout: int = 60, trace: Path | None = None) -> None:
        """`trace`: a file for every instruction that runs (large)."""
        code = [(at, a, self.peek(at, b - a)) for _, at, [(a, b)] in PARTS[:2]]
        self._step(END)
        work, src, tool = tmp_path / "fwsim", SIM / "gf1fw", TOOLCHAIN.tool
        work.mkdir()
        try:
            for name, _, spans in PARTS:
                (work / f"{name}.bin").write_bytes(b"".join(self.image[a:b] for a, b in spans))
            (work / "steps.bin").write_bytes(b"".join(self.steps))
            run_tool([tool("as"), "-I", str(work), "-o", str(work / "s.o"), str(src / "run.S")])
            run_tool([tool("gcc"), "-O1", "-ffreestanding", "-fno-builtin", "-c", str(src / "run.c"), "-o", str(work / "c.o")])
            run_tool([tool("ld"), "-Ttext=0x71000000", "-Tdata=0x71100000", "-Tbss=0x71200000", "--section-start=.steps=0x72000000",
                      *(f"--section-start=.{name}={at:#x}" for name, at, _ in PARTS), "--no-warn-rwx-segments",
                      "-o", str(work / "sim.elf"), str(work / "s.o"), str(work / "c.o")])
            done = subprocess.run([tool("run"), "--memory-delete", "all", "--memory-alias", ALIAS, *(x for m in MEMORY for x in ("--memory-region", m)),
                                   *(["--trace-insn=on", "--trace-file", str(trace)] if trace else []), str(work / "sim.elf")],
                                  check=False, capture_output=True, timeout=timeout)
        finally:
            shutil.rmtree(work)  # Panasonic's code: leave none behind
        # The simulator itself ends with 0 when it stops at a fault; run.S ends with 42.
        assert done.returncode == 42, f"exit status {done.returncode}\n{done.stderr.decode(errors='replace')[-2000:]}"
        i = 0
        for fill in self.fills:
            i = fill(done.stdout, i)
        assert i == len(done.stdout), f"{len(done.stdout)} bytes of results, not {i}"
        for at, a, now in code:  # the camera cannot write its flash, the simulator can: a stray write is a fault of the test
            want = bytearray(self.image[a:a + len(now.raw)])
            for s in self.spied:
                if at <= s < at + len(want):
                    want[s - at:s - at + 5] = now.raw[s - at:s - at + 5]
            if at <= self.own[0] < self.own[1] <= at + len(want):
                want[self.own[0] - at:self.own[1] - at] = now.raw[self.own[0] - at:self.own[1] - at]
            if now.raw != want:
                where = next(k for k, (x, y) in enumerate(zip(now.raw, want)) if x != y)
                raise AssertionError(f"the run wrote over the firmware's code at {at + where:#x}")
