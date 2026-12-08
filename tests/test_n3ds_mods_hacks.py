from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class N3dsModsHackTests(unittest.TestCase):
    @unittest.skipUnless(sys.platform.startswith('linux') and shutil.which('c++'), 'Linux compiler required')
    def test_older_hacks_play_in_folders_of_their_own(self):
        with tempfile.TemporaryDirectory(prefix='fulldex-3ds-mods-hacks-') as folder:
            binary = Path(folder) / 'n3ds-mods-hacks'
            subprocess.run(['c++', '-std=c++17', '-pthread', '-I' + str(ROOT / 'frontend'),
                            str(ROOT / 'tests/test_n3ds_mods_hacks.cpp'), '-o', str(binary)], check=True)
            env = dict(os.environ, HOME=folder, XDG_DATA_HOME=folder, XDG_CONFIG_HOME=folder)
            subprocess.run([str(binary), folder], check=True, timeout=60, env=env)


if __name__ == '__main__':
    unittest.main()
