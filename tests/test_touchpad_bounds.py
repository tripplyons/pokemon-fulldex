from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class TouchPadBoundsTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("pkg-config") and shutil.which("c++"), "SDL compiler tools required")
    def test_face_button_bounds(self):
        flags = subprocess.run(["pkg-config", "--cflags", "--libs", "sdl2"], capture_output=True, text=True)
        if flags.returncode:
            self.skipTest("SDL development package required")
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "bounds"
            subprocess.run([
                "c++", "-std=c++17", "-I" + str(ROOT / "frontend"),
                str(Path(__file__).with_suffix(".cpp")), "-o", str(exe), *shlex.split(flags.stdout)
            ], check=True)
            subprocess.run([str(exe)], check=True, timeout=20)
