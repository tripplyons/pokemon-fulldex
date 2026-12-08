"""#323 source checks: Launch With OpenGL syncs the save exactly as Play does (SyncSave(..., true) once,
right before the start; the copy back after the game is the poll Play uses), and its OpenGL flag lives
in memory only (GameActivity), so the next ordinary Play follows the Graphics setting."""
from pathlib import Path
import re, unittest
ROOT = Path(__file__).resolve().parents[1]
P = (ROOT / 'frontend/pc_launcher.cpp').read_text(encoding='utf-8')
G = (ROOT / 'tools/android/allgames/java/io/github/mamesj/pokemonds/GameActivity.java').read_text(encoding='utf-8')
F = (ROOT / 'tools/android/n3ds/java/io/github/mamesj/omeganx/FullDex3ds.java').read_text(encoding='utf-8')
SYNC = 'N3ds::SyncSave(g, fo.saves + "/" + g.saveName, true);'
def block(start, end):
    i = P.index(start); return P[i:P.index(end, i)]
class LaunchOpenGlSourceTests(unittest.TestCase):
    def test_same_save_sync_as_play(self):
        play = block('JavaBool("threeDsBusy")) { note = JavaString("threeDsNote"); if (note.empty()) note = "WAIT FOR " + name', 'note = "STARTING " + name;')
        gl = block('if (item == 12 && valid', 'note = name + ": STARTING WITH OPENGL";')
        self.assertEqual(play.count(SYNC), 1); self.assertEqual(gl.count(SYNC), 1)
        self.assertRegex(play, re.escape(SYNC) + r'[^\n]*\n\s*JavaStringArg\("threeDsPlay", N3ds::IdOf\(g\)\);')
        self.assertRegex(gl, re.escape(SYNC) + r'[^\n]*\n\s*JavaStringArg\("threeDsPlayOpenGl", N3ds::IdOf\(g\)\);')
        self.assertEqual(gl.count('SyncSave'), 1)
        self.assertNotIn('threeDsPlay"', gl)
    def test_restart_keeps_gl_in_memory_only(self):
        self.assertIn('private static volatile boolean playing3dsOpenGl;', G)
        self.assertIn('if (playing3dsOpenGl) threeDsPlayOpenGl(playing3ds);', G)
        self.assertIn('} else playing3dsOpenGl = false;', G)
        play = G[G.index('public static void threeDsPlay(String id)'):G.index('public static boolean threeDsCanForceOpenGl')]
        self.assertIn('playing3dsOpenGl = false;', play)
        for w in ('prefs().edit()', 'settings.toml', 'vulkan-failed'):
            self.assertNotIn(w, G[G.index('threeDsCanForceOpenGl'):G.index('public static void restart()')])
        self.assertNotIn('settings.toml', F); self.assertNotIn('vulkan-failed.txt', F.replace('data/vulkan-failed.txt stay', ''))
    def test_lookup_signature(self):
        self.assertIn('public static boolean canForceOpenGl()', F)
        self.assertEqual(F.count('getMethod("prepare", Context.class, String.class, boolean.class)'), 2)
        self.assertIn('call3ds("canForceOpenGl", new Class<?>[0])', G)
        self.assertIn('call3ds("play", new Class<?>[] { android.app.Activity.class, String.class, int.class, boolean.class }, self, id, PLAY_3DS, true)', G)
if __name__ == '__main__':
    unittest.main()
