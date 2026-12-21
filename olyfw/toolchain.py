"""Find the mn10300-elf cross toolchain (GCC + binutils) that builds the plugin.

Looked for in this order:
1. $EP2_TOOLCHAIN, the install prefix (the folder that holds bin/mn10300-elf-gcc);
2. mn10300-elf-gcc on PATH;
3. /opt/mn10300-elf (Linux, WSL).

On Windows with none of these, the plugin build runs inside WSL instead (see __main__.py): the
default WSL distro, or $EP2_WSL_DISTRO, must have python3 >= 3.11 and the toolchain.
"""

import os
import shutil
from dataclasses import dataclass
from pathlib import Path

NAME = "mn10300-elf"
EXE = ".exe" if os.name == "nt" else ""


@dataclass(frozen=True)
class Toolchain:
    prefix: Path

    def tool(self, name: str) -> str:
        return str(self.prefix / "bin" / f"{NAME}-{name}{EXE}")


def _ok(prefix: Path) -> bool:
    return (prefix / "bin" / f"{NAME}-gcc{EXE}").is_file()


def find() -> Toolchain | None:
    env = os.environ.get("EP2_TOOLCHAIN")
    if env:
        if not _ok(Path(env)):
            raise SystemExit(f"EP2_TOOLCHAIN={env}: no bin/{NAME}-gcc{EXE} there")
        return Toolchain(Path(env).absolute())
    gcc = shutil.which(f"{NAME}-gcc")
    if gcc:
        return Toolchain(Path(gcc).resolve().parents[1])
    if os.name != "nt" and _ok(Path("/opt") / NAME):
        return Toolchain(Path("/opt") / NAME)
    return None
