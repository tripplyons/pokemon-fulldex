from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class BoundlessTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_named_hack_recognition_and_isolated_save(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / ('boundless.exe' if os.name == 'nt' else 'boundless')
            subprocess.run(['c++', '-std=c++17', '-pthread', str(ROOT / 'tests/test_boundless_local_compat.cpp'), '-o', str(exe)], check=True)
            subprocess.run([str(exe), folder], check=True)

    @unittest.skipUnless(os.name == 'nt' and shutil.which('c++') and (ROOT / 'build-boundless/melonDS/src/libcore.a').exists(), 'Windows Boundless core build required')
    def test_real_core_expanded_flash_write_and_reload(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / ('cart.exe' if os.name == 'nt' else 'cart')
            subprocess.run(['c++', '-std=c++17', '-O1', '-pthread',
                            '-I' + str(ROOT / 'melonDS/src'), '-I' + str(ROOT / 'frontend'),
                            str(ROOT / 'tests/test_boundless_cart.cpp'),
                            str(ROOT / 'frontend/platform.cpp'), str(ROOT / 'melonDS/src/NDSCart.cpp'),
                            str(ROOT / 'build-boundless/melonDS/src/libcore.a'),
                            str(ROOT / 'build-boundless/melonDS/src/teakra/src/libteakra.a'),
                            '-static', '-lws2_32', '-lwinmm', '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_named_hack_save_size_is_used_by_play_health_and_import(self):
        s = (ROOT / 'frontend/saves_page.h').read_text()
        self.assertIn('g.platform == DS ? DsSaveBytes(g) : SavesWant3ds(g)', s)
        self.assertIn('s.dsBytes = DsSaveBytes(g);', s)
        self.assertIn('SaveHealthOfData(d, s.ds, true, SavesWant(s))', s)
        self.assertNotIn('SaveHealthOfData(d, s.ds, true, s.want)', s)
        self.assertIn('s.want ? "3DS games have no save states', s)

    def test_hardware_override_preserves_rom_identity(self):
        cart = (ROOT / 'melonDS/src/NDSCart.cpp').read_text()
        self.assertIn('ReadROMParams(paramscode, &romparams)', cart)
        self.assertIn('romparams.GameCode = gamecode;', cart)
        self.assertIn("if (((paramscode >> 8) & 0xFF) < 'P')", cart)
        main = (ROOT / 'frontend/main.cpp').read_text()
        self.assertIn('cartArgs.ROMParamsCode = DsHackProfiles::CartridgeCode(*hack);', main)
        self.assertIn('opt.romHack = true;', main)
        launcher = (ROOT / 'frontend/pc_launcher.cpp').read_text()
        self.assertIn('FuncsCode(g.code)', launcher)
        self.assertIn('FuncsCode(game.code)', launcher)

if __name__ == '__main__':
    unittest.main()
