"""Diamond's, Pearl's and Platinum's wide layouts (frontend/dpptwide.h) without a ROM."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DpptWideTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++") and shutil.which("sdl2-config"), "C++ and SDL required")
    def test_layouts(self):
        flags = subprocess.check_output(["sdl2-config", "--cflags"], text=True).split()
        with tempfile.TemporaryDirectory(prefix="fulldex-dpptwide-") as folder:
            exe = Path(folder) / "dpptwide"
            subprocess.run(["c++", "-O1", "-UNDEBUG", "-std=c++17", "-I" + str(ROOT / "frontend"), "-I" + str(ROOT / "melonDS/src"),
                            str(ROOT / "tests/test_dpptwide.cpp"), "-o", str(exe)] + flags, check=True)
            subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == "__main__":
    unittest.main()
