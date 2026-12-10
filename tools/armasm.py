import os
import shutil
import subprocess
import tempfile
from pathlib import Path

DEFAULT_PREFIX = "arm-linux-gnueabihf-"


def cross_prefix() -> str:
    return os.environ.get("GCC_ARM_PREFIX", DEFAULT_PREFIX)


def have_cross_tools() -> bool:
    prefix = cross_prefix()
    return all(shutil.which(prefix + tool) for tool in ("gcc", "objcopy"))


def assemble(source: Path) -> bytes:
    prefix = cross_prefix()
    with tempfile.TemporaryDirectory() as tmp:
        obj = Path(tmp, "out.o")
        raw = Path(tmp, "out.bin")
        subprocess.run(
            [prefix + "gcc", "-c", "-march=armv7-a", "-mfpu=vfpv3-d16", "-o", obj, source],
            check=True,
        )
        subprocess.run(
            [prefix + "objcopy", "-O", "binary", "-j", ".text", obj, raw],
            check=True,
        )
        return raw.read_bytes()
