from pathlib import Path
import os, shutil, subprocess, tempfile, unittest
ROOT = Path(__file__).resolve().parents[1]
class LaunchOpenGlMenuTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_row_only_with_capability(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / 'menu'
            subprocess.run(['c++', '-std=c++17', '-O1', '-pthread', '-I' + str(ROOT / 'frontend'),
                            str(ROOT / 'tests/test_launch_opengl_menu.cpp'), str(ROOT / 'frontend/launcher_cjk.cpp'), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
if __name__ == '__main__':
    unittest.main()
