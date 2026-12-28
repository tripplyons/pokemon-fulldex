from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class SteadyMusicTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_busy_only_fast_keeps_live_battle_sfx(self):
        ff_music = (ROOT / 'frontend/ff_music.h').read_text()
        use_for = ff_music[ff_music.index('    static bool UseFor('):ff_music.index('    // The copy\'s console')]
        main_cpp = (ROOT / 'frontend/main.cpp').read_text()
        self.assertIn('FfMusic::UseFor(emuSpeed, emuBusyOnly, emuTapSlow)', main_cpp)
        self.assertIn('FfMusic::UseFor(speed, busyFast && !fastRequested, ffTapSlow)', main_cpp)

        harness = (
            '#include <cassert>\n'
            'struct FfMusic {\n'
            + use_for
            + '};\n'
            'int main() {\n'
            '    // Normal speed never replaces live audio with music-only copy.\n'
            '    assert(!FfMusic::UseFor(1, false, false));\n'
            '    assert(!FfMusic::UseFor(1, true, false));\n'
            '    // Automatic SPEED UP WAITS (busyOnlyFast) keeps live audio for cries and battle SFX (#353).\n'
            '    assert(!FfMusic::UseFor(4, true, false));\n'
            '    // User-requested fast forward uses steady music.\n'
            '    assert(FfMusic::UseFor(4, false, false));\n'
            '    // Direction tap brake while holding fast forward keeps steady music.\n'
            '    assert(FfMusic::UseFor(1, false, true));\n'
            '    return 0;\n'
            '}\n'
        )
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / 'test.cpp'
            exe = Path(td) / 'test'
            src.write_text(harness)
            subprocess.run(['c++', '-std=c++20', str(src), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_copy_runs_beside_the_game(self):
        """Android: Kick runs the copy's frames on its own thread, and Wait gives all their sound."""
        ff_music = (ROOT / 'frontend/ff_music.h').read_text()
        kick = ff_music[ff_music.index('    bool Kick('):ff_music.index("    // The game's volume for each song's player")]
        aside = ff_music[ff_music.index('private:\n    void Aside()'):]
        harness = (
            '#include <cassert>\n#include <condition_variable>\n#include <cstdint>\n#include <cstdlib>\n'
            '#include <functional>\n#include <mutex>\n#include <thread>\n'
            'namespace SsrProf { bool On = false; }\n'
            'static void SsrThreadOnAnyCore() {}\n'
            'struct FfMusic {\n'
            '    int calls = 0; std::thread::id ran;\n'
            '    int Frame(int16_t* out, int most) {\n'
            '        ran = std::this_thread::get_id(); calls++;\n'
            '        const int n = most < 800 ? most : 800;\n'
            '        for (int i = 0; i < n * 2; i++) out[i] = (int16_t)calls;\n'
            '        return n;\n'
            '    }\n'
            + kick + aside +
            'int main() {\n'
            '    static int16_t out[2000 * 2];\n'
            '    { FfMusic never; } // (no thread was made: nothing to end)\n'
            '    FfMusic m;\n'
            '    for (int i = 0; i < 2000; i++) {\n'
            '        m.calls = 0;\n'
            '        assert(m.Kick(3, out, 2000));\n'
            '        assert(m.Wait() == 2000); // (800, 800 and what room is left)\n'
            '        assert(m.calls == 3 && m.ran != std::this_thread::get_id());\n'
            '        assert(out[0] == 1 && out[1600] == 2 && out[3999] == 3);\n'
            '    }\n'
            '    SsrProf::On = true;\n'
            '    assert(!m.Kick(1, out, 2000)); // (the timing tool: one thread, the caller runs them)\n'
            '}\n'
        )
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / 'test.cpp'
            exe = Path(td) / 'test'
            src.write_text(harness)
            subprocess.run(['c++', '-std=c++20', '-pthread', '-D__ANDROID__', str(src), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True, timeout=60)

    def test_two_consoles_share_nothing_they_write(self):
        """The copy may run on another thread than the game: what both would write is kept apart."""
        nds = (ROOT / 'melonDS/src/NDS.cpp').read_text()
        gpu = (ROOT / 'melonDS/src/GPU.cpp').read_text()
        self.assertIn('if constexpr (cpuMode == CPUExecuteMode::JIT) Current = this;', nds)
        self.assertNotIn('static Seen seen', nds)
        self.assertIn('const bool skip2D = GPU3D.Unseen ||', gpu)
        self.assertIn('if (line < 192 && skip2D && !GPU3D.Unseen)', gpu)
        self.assertIn('else if (VCount == 262 && !GPU3D.Unseen)', gpu)
        self.assertNotIn('rc_frame_hidden', (ROOT / 'frontend/ff_music.h').read_text())


if __name__ == '__main__':
    unittest.main()
