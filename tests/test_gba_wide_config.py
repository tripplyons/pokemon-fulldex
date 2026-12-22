# The mGBA program's config.ini must not change how the GBA player starts a game: reading it cleared
# the player's own values, so the game lost its widescreen. Builds tests/test_gba_wide_config.cpp with
# the player's own lines, on a small model of mGBA's configuration, and on the real one where there is
# one built (as for test_gba_wide_wrap.py). GBAW_MGBA: the patched mGBA's source folder;
# GBAW_MGBA_BUILD: the folder with its libmgba.a (static). No ROM needed.
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
MGBA = Path(os.environ.get('GBAW_MGBA', str(Path.home() / 'pokemon-gba-wide/mgba')))
BUILD = Path(os.environ.get('GBAW_MGBA_BUILD', str(MGBA / 'build')))

# Each core of the player: its source, where its settings start, and the line after them.
CORES = {
    'player_config.h': ('main.cpp', 'mCoreInitConfig(core, nullptr);', 'core->setVideoBuffer('),
    'music_config.h': ('ff_music_gba.h', 'mCoreInitConfig(c->core, nullptr);', 'c->video.assign('),
    'link_config.h': ('link_gba.h', 'mCoreInitConfig(other, nullptr);', 'video.assign('),
}
# (test_gba_wide_config.cpp's 22 columns each side)
WANTED = {'player gba': 240 + 2 * 22, 'player gb': 160 + 2 * 22}
CONFIGS = {
    # (what the mGBA program writes after a first start: no setting a core reads, and it cleared them all the same)
    'keys only': '[gba.input.QT_K]\nkeyA=88\nkeyB=90\n\n[ports.qt]\nheight=905\nwidth=744\n',
    'settings': 'mute=1\nvolume=16\nuseBios=1\nskipBios=0\nframeskip=3\nidleOptimization=ignore\n'
                'gb.model=DMG\ngb.colors=0\nsgb.borders=1\ngba.wideExtra=4\ngb.wideExtra=4\n',
}


class GbaWideConfigTests(unittest.TestCase):
    def check(self, flags=(), libraries=()):
        with tempfile.TemporaryDirectory() as folder:
            temp = Path(folder)
            for header, (name, start, end) in CORES.items():
                source = (ROOT / 'gba/frontend' / name).read_text(encoding='utf-8')
                begin = source.index(start)
                (temp / header).write_text(source[begin:source.index(end, begin)], encoding='utf-8')
            exe = temp / ('wide-config.exe' if os.name == 'nt' else 'wide-config')
            subprocess.run(['c++', '-std=c++17', '-I' + str(temp), *flags, str(ROOT / 'tests/test_gba_wide_config.cpp'),
                            *libraries, '-o', str(exe)], check=True)

            def start_with(config):
                # (its own folder for each, also as the working folder: mGBA looks for a portable.ini there)
                home = Path(tempfile.mkdtemp(dir=folder))
                file = home / 'mgba/config.ini'
                file.parent.mkdir()
                if config is not None:
                    file.write_text(config, encoding='utf-8')
                env = dict(os.environ, XDG_CONFIG_HOME=str(home), HOME=str(home))
                out = subprocess.run([str(exe)], env=env, cwd=home, check=True, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL, universal_newlines=True).stdout
                self.assertEqual(file.read_text(encoding='utf-8') if file.exists() else None, config)
                return dict(line.split(': ', 1) for line in out.splitlines())

            alone = start_with(None)
            self.assertEqual({name: int(alone[name].split()[1]) for name in WANTED}, WANTED)
            for name, config in CONFIGS.items():
                with self.subTest(config=name):
                    self.assertEqual(start_with(config), alone)

    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_config_ini_changes_nothing(self):
        self.check()

    @unittest.skipUnless(os.name != 'nt' and shutil.which('c++') and (BUILD / 'libmgba.a').exists(),
                         'patched mGBA built as a static library required')
    def test_config_ini_changes_nothing_in_mgba(self):
        libraries = [str(BUILD / 'libmgba.a'), '-lm', '-lpthread']
        if sys.platform == 'darwin':
            libraries += ['-framework', 'CoreFoundation']
        # (mGBA's headers depend on these: they change what its structures hold)
        self.check(['-DWITH_MGBA', '-DENABLE_VFS', '-DENABLE_DIRECTORIES', '-I' + str(MGBA / 'include'),
                    '-I' + str(BUILD / 'include')], libraries)


if __name__ == '__main__':
    unittest.main()
