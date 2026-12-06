from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class BoundlessBlack2Tests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_listed_as_a_black_2_hack_with_its_own_save(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / ('bb2_launcher.exe' if os.name == 'nt' else 'bb2_launcher')
            subprocess.run(['c++', '-std=c++17', '-pthread', str(ROOT / 'tests/test_boundless_black2_launcher.cpp'),
                            '-o', str(exe)], check=True)
            rom = Path(folder) / 'Boundless Black 2 v1.0.nds'
            header = bytearray(0x200)
            header[:10] = b'POKEMON B2'  # Distinguish the hack from the unrelated DS cartridge with code IMWE.
            header[0x0C:0x10] = b'IMWE'
            with rom.open('wb') as out:
                out.write(header)
                out.truncate(1 << 20)
            subprocess.run([str(exe), str(rom)], check=True)

    @unittest.skipUnless(shutil.which('c++') and shutil.which('sdl2-config'), 'C++ and SDL required')
    def test_mega_button_field_effects_dexnav_and_later_pokemon(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / 'bb2_screens'
            flags = subprocess.check_output(['sdl2-config', '--cflags', '--libs'], text=True).split()
            subprocess.run(['c++', '-std=c++17', '-O1', '-pthread', '-I' + str(ROOT / 'frontend'),
                            str(ROOT / 'tests/test_boundless_black2.cpp'), '-o', str(exe)] + flags, check=True)
            env = dict(os.environ, SDL_VIDEODRIVER='dummy')
            result = subprocess.run([str(exe)], check=True, env=env, capture_output=True, text=True)
            self.assertIn('PASS', result.stdout)


if __name__ == '__main__':
    unittest.main()
