"""Black, White, Black 2 and White 2 wide layouts (frontend/gen5wide.h) without a ROM."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Gen5WideTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++") and shutil.which("sdl2-config"), "C++ and SDL required")
    def test_boxes_pages_and_views(self):
        flags = subprocess.check_output(["sdl2-config", "--cflags"], text=True).split()
        with tempfile.TemporaryDirectory(prefix="fulldex-gen5wide-") as folder:
            exe = Path(folder) / "gen5wide"
            subprocess.run(["c++", "-O1", "-UNDEBUG", "-std=c++17", "-I" + str(ROOT / "frontend"), "-I" + str(ROOT / "melonDS/src"),
                            str(ROOT / "tests/test_gen5wide.cpp"), "-o", str(exe)] + flags, check=True)
            subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == "__main__":
    unittest.main()
