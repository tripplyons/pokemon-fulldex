"""#323 Launch With OpenGL on the JVM: the kit's own Oras.java (SSR_3DS_ANDROID_KIT) and FullDex3ds.java
against stub Android classes, in disposable folders. SSR_3DS_ANDROID_OLD_KIT: also a kit with only
prepare(Context, String) (the row hidden). Skipped without javac or a kit."""
from pathlib import Path
import os, shutil, subprocess, tempfile, unittest
ROOT = Path(__file__).resolve().parents[1]
T = ROOT / 'tests/android/force_opengl'

def build(folder, kit, fulldex3ds):
    out = Path(folder); out.mkdir(parents=True, exist_ok=True)
    srcs = [str(p) for p in (T / 'stubs').rglob('*.java')] + [str(p) for p in (T / 'kitstubs').rglob('*.java')]
    srcs += [str(Path(kit) / 'java/io/github/mamesj/omeganx/Oras.java'), str(fulldex3ds)]
    srcs += [str(T / 'ForceOpenGlTest.java'), str(T / 'OldFullDex3dsTest.java')]
    subprocess.run(['javac', '-nowarn', '--release', '11', '-d', str(out)] + srcs, check=True)
    return out

class ForceOpenGlTests(unittest.TestCase):
    FD = ROOT / 'tools/android/n3ds/java/io/github/mamesj/omeganx/FullDex3ds.java'

    @unittest.skipUnless(shutil.which('javac') and os.environ.get('SSR_3DS_ANDROID_KIT'), 'javac and SSR_3DS_ANDROID_KIT required')
    def test_new_kit(self):
        with tempfile.TemporaryDirectory() as d:
            cls = build(Path(d) / 'cls', os.environ['SSR_3DS_ANDROID_KIT'], self.FD)
            subprocess.run(['java', '-cp', str(cls), 'io.github.mamesj.omeganx.ForceOpenGlTest', str(Path(d) / 'work'), 'new'], check=True, timeout=120)

    @unittest.skipUnless(shutil.which('javac') and os.environ.get('SSR_3DS_ANDROID_OLD_KIT'), 'javac and SSR_3DS_ANDROID_OLD_KIT required')
    def test_old_kit(self):
        with tempfile.TemporaryDirectory() as d:
            cls = build(Path(d) / 'cls', os.environ['SSR_3DS_ANDROID_OLD_KIT'], self.FD)
            subprocess.run(['java', '-cp', str(cls), 'io.github.mamesj.omeganx.ForceOpenGlTest', str(Path(d) / 'work'), 'old'], check=True, timeout=120)

    @unittest.skipUnless(shutil.which('javac') and os.environ.get('SSR_3DS_ANDROID_KIT') and os.environ.get('SSR_OLD_FULLDEX3DS'), 'javac, a kit and SSR_OLD_FULLDEX3DS required')
    def test_old_fulldex3ds(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d) / 'cls'; out.mkdir()
            srcs = [str(p) for p in (T / 'stubs').rglob('*.java')] + [str(p) for p in (T / 'kitstubs').rglob('*.java')]
            srcs += [os.environ['SSR_3DS_ANDROID_KIT'] + '/java/io/github/mamesj/omeganx/Oras.java', os.environ['SSR_OLD_FULLDEX3DS'], str(T / 'OldFullDex3dsTest.java')]
            subprocess.run(['javac', '-nowarn', '--release', '11', '-d', str(out)] + srcs, check=True)
            subprocess.run(['java', '-cp', str(out), 'io.github.mamesj.omeganx.OldFullDex3dsTest'], check=True, timeout=60)

if __name__ == '__main__':
    unittest.main()
