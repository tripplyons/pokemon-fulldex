package io.github.mamesj.omeganx;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import java.io.*;
import java.lang.reflect.Method;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.Arrays;

/** #323 Launch With OpenGL, on the JVM: the kit's real Oras.java and FullDex3ds.java against stub
 *  Android classes, disposable folders only. args: work folder, "new" (a kit with
 *  prepare(Context, String, boolean)) or "old" (a kit with only prepare(Context, String)). */
public class ForceOpenGlTest {
    static final String ID = "000400000011C400";
    static int checks;
    static void check(boolean ok, String what) { checks++; if (!ok) throw new AssertionError(what); System.out.println("  ok  " + what); }

    static Activity phone(File root, boolean vkLib) throws IOException {
        Activity a = new Activity();
        a.filesDir = new File(root, "files"); a.filesDir.mkdirs();
        a.externalDir = new File(root, "external"); a.externalDir.mkdirs();
        File lib = new File(root, "lib"); lib.mkdirs();
        a.info.nativeLibraryDir = lib.getPath();
        if (vkLib) new File(lib, "libpocketnative_vk.so").createNewFile();
        return a;
    }
    static File settings(Context c) { return new File(new File(c.getFilesDir(), "config"), "settings.toml"); }
    static File failed(Context c) { return new File(new File(Oras.folder(c, ID), "data"), "vulkan-failed.txt"); }
    static void graphics(Context c, String g, long mtime) throws IOException {
        File s = settings(c); s.getParentFile().mkdirs();
        Files.write(s.toPath(), ("[video]\ngraphics = \"" + g + "\"\nscale = 3\n").getBytes("UTF-8"));
        s.setLastModified(mtime);
    }
    static String hash(File f) throws Exception {
        if (!f.exists()) return "absent";
        byte[] d = MessageDigest.getInstance("SHA-256").digest(Files.readAllBytes(f.toPath()));
        StringBuilder b = new StringBuilder(); for (byte x : d) b.append(String.format("%02x", x)); return b.toString() + "@" + f.lastModified();
    }
    static String tree(File dir) throws Exception {
        StringBuilder b = new StringBuilder();
        if (!dir.exists()) return "absent";
        try (java.util.stream.Stream<Path> s = Files.walk(dir.toPath())) {
            for (Path p : (Iterable<Path>) s.sorted()::iterator) {
                File f = p.toFile();
                b.append(dir.toPath().relativize(p)).append(f.isFile() ? " " + hash(f) : "/").append('\n');
            }
        }
        return b.toString();
    }
    /** FullDex3ds.play and its thread, to the intent it started (or null) and its note. */
    static Intent play(Activity a, boolean openGl) throws Exception {
        int before = a.started.size();
        if (openGl) FullDex3ds.play(a, ID, 4204, true); else FullDex3ds.play(a, ID, 4204);
        for (int i = 0; i < 500 && FullDex3ds.busy(); i++) Thread.sleep(10);
        check(!FullDex3ds.busy(), "play finished (" + (openGl ? "Launch With OpenGL" : "Play") + ")");
        return a.started.size() > before ? a.started.get(a.started.size() - 1) : null;
    }

    public static void main(String[] args) throws Exception {
        File work = new File(args[0]);
        boolean newKit = args[1].equals("new");
        System.out.println("kit: " + (newKit ? "new (prepare(Context, String, boolean))" : "old (prepare(Context, String) only)"));
        boolean has3 = false;
        for (Method m : Oras.class.getMethods()) if (m.getName().equals("prepare") && m.getParameterCount() == 3) has3 = true;
        check(has3 == newKit, "the kit under test is the " + args[1] + " kit");
        check(FullDex3ds.canForceOpenGl() == newKit, "canForceOpenGl() is " + newKit + " (the row is " + (newKit ? "shown" : "hidden") + ")");
        check(Modifier(FullDex3ds.class.getMethod("canForceOpenGl")), "canForceOpenGl is public static (GameActivity.call3ds finds it by name)");
        // (as GameActivity.call3ds: getMethod(name, types).invoke(null) on FullDex3ds)
        Object viaCall3ds = Class.forName("io.github.mamesj.omeganx.FullDex3ds").getMethod("canForceOpenGl").invoke(null);
        check(Boolean.valueOf(newKit).equals(viaCall3ds), "call3ds(\"canForceOpenGl\") gives " + newKit);
        Object viaPlay4 = Class.forName("io.github.mamesj.omeganx.FullDex3ds").getMethod("play", Activity.class, String.class, int.class, boolean.class);
        check(viaPlay4 != null, "call3ds finds play(Activity, String, int, boolean)");

        // (a) Vulkan saved, the Vulkan library in the app, no failure marker: Launch With OpenGL.
        File root = new File(work, args[1] + "-a"); Activity a = phone(root, true);
        long t0 = System.currentTimeMillis() / 1000 * 1000 - 60000;
        graphics(a, "vulkan", t0);
        File save = new File(new File(new File(Oras.folder(a, ID), "data"), "savedata"), "main");
        save.getParentFile().mkdirs(); Files.write(save.toPath(), "DISPOSABLE-SAVE-1".getBytes("UTF-8"));
        String cfgBefore = tree(new File(a.getFilesDir(), "config")), dataBefore = tree(new File(Oras.folder(a, ID), "data"));
        Intent forced = play(a, true);
        if (newKit) {
            check(forced != null && forced.target == GameActivity.class, "(a) Launch With OpenGL with Vulkan saved starts GameActivity (OpenGL ES), not GameActivityVk");
            check(Oras.folder(a, ID).getAbsolutePath().equals(forced.getStringExtra("game")), "(a) the same game folder extra as Play");
            check(FullDex3ds.note().isEmpty(), "(a) no note");
        } else {
            check(forced == null, "(c) older kit: Launch With OpenGL starts nothing (no prepare call)");
            check(FullDex3ds.note().equals("THIS VERSION OF THE 3DS GAMES CANNOT LAUNCH WITH OPENGL"), "(c) older kit: it says why");
        }
        check(tree(new File(a.getFilesDir(), "config")).equals(cfgBefore), "settings.toml (and config/) unchanged after Launch With OpenGL");
        check(tree(new File(Oras.folder(a, ID), "data")).equals(dataBefore), "data/ unchanged: no vulkan-failed.txt made, disposable save's SHA-256 and mtime the same");
        check(!failed(a).exists(), "no vulkan-failed.txt");
        // (b) the next ordinary Play follows the saved preference.
        Intent next = play(a, false);
        check(next != null && next.target == GameActivityVk.class, "(b) the next ordinary Play starts GameActivityVk (Vulkan saved)");
        check(tree(new File(a.getFilesDir(), "config")).equals(cfgBefore) && tree(new File(Oras.folder(a, ID), "data")).equals(dataBefore), "(b) settings.toml and data/ still unchanged");
        if (newKit) {
            check(Oras.prepare(a, ID).target == GameActivityVk.class, "prepare(Context, String) unchanged: Vulkan");
            check(prepare3(a, false).target == GameActivityVk.class, "prepare(..., false) is prepare(Context, String)");
            check(prepare3(a, true).target == GameActivity.class, "prepare(..., true): GameActivity");
            check(Oras.prepare(a, ID).target == GameActivityVk.class, "prepare(Context, String) after a forced one: Vulkan again");
        }

        // The existing rules still hold: a failure marker newer than the setting, or OpenGL saved.
        File rootF = new File(work, args[1] + "-failed"); Activity f = phone(rootF, true);
        graphics(f, "vulkan", t0);
        failed(f).getParentFile().mkdirs(); Files.write(failed(f).toPath(), "x".getBytes()); failed(f).setLastModified(t0 + 1000);
        String fb = hash(failed(f)), sb = hash(settings(f));
        Intent ff = play(f, true), fo = play(f, false);
        if (newKit) check(ff != null && ff.target == GameActivity.class, "Vulkan failed here: Launch With OpenGL is GameActivity");
        check(fo != null && fo.target == GameActivity.class, "Vulkan failed here: ordinary Play is GameActivity (existing rule)");
        check(hash(failed(f)).equals(fb) && hash(settings(f)).equals(sb), "vulkan-failed.txt and settings.toml untouched (bytes and mtime)");
        File rootG = new File(work, args[1] + "-gl"); Activity g = phone(rootG, true);
        graphics(g, "opengl", t0);
        Intent gf = play(g, true), go = play(g, false);
        if (newKit) check(gf != null && gf.target == GameActivity.class, "OpenGL saved: Launch With OpenGL is GameActivity");
        check(go != null && go.target == GameActivity.class, "OpenGL saved: Play is GameActivity");
        File rootN = new File(work, args[1] + "-novk"); Activity nv = phone(rootN, false);
        graphics(nv, "vulkan", t0);
        Intent nvo = play(nv, false);
        check(nvo != null && nvo.target == GameActivity.class, "no Vulkan library in the app: Play is GameActivity (existing rule)");

        // A prepare that throws IOException: the same note from Play and from Launch With OpenGL.
        File rootE = new File(work, args[1] + "-ioerror"); Activity e = phone(rootE, true);
        graphics(e, "vulkan", t0);
        File title = new File(Oras.folder(e, ID), "title.so"); title.getParentFile().mkdirs(); Files.write(title.toPath(), new byte[] { 1, 2, 3 });
        Files.write(new File(e.getFilesDir(), "code").toPath(), new byte[0]); // (code/ is a file: copying title.so there fails)
        Intent pe = play(e, false);
        String playNote = FullDex3ds.note();
        check(pe == null && playNote.startsWith("COULD NOT START THE GAME: "), "Play with a failing copy: note \"" + playNote + "\"");
        if (newKit) {
            Intent fe = play(e, true);
            String forcedNote = FullDex3ds.note();
            check(fe == null && forcedNote.equals(playNote), "Launch With OpenGL with the same failure: the identical note (IOException unwrapped)");
        }

        if (newKit) lookupLocks();
        System.out.println("PASS " + checks + " checks (" + args[1] + " kit)");
    }
    // (by name, so this compiles with an older kit too)
    static Intent prepare3(Context c, boolean gl) throws Exception {
        return (Intent) Oras.class.getMethod("prepare", Context.class, String.class, boolean.class).invoke(null, c, ID, gl);
    }
    static boolean Modifier(Method m) { return java.lang.reflect.Modifier.isPublic(m.getModifiers()) && java.lang.reflect.Modifier.isStatic(m.getModifiers()); }

    // Plan v3's lookup table with the plan's two stub kits, plus the unwrap.
    public static final class KitNew {
        static Throwable fail;
        public static Intent prepare(Context c, String id) throws IOException { return prepare(c, id, false); }
        public static Intent prepare(Context c, String id, boolean forceOpenGl) throws IOException {
            if (fail instanceof IOException) throw (IOException) fail;
            if (fail instanceof RuntimeException) throw (RuntimeException) fail;
            if (fail instanceof Error) throw (Error) fail;
            return new Intent(c, forceOpenGl ? GameActivity.class : GameActivityVk.class);
        }
    }
    public static final class KitOld {
        public static Intent prepare(Context c, String id) throws IOException { return new Intent(c, GameActivityVk.class); }
    }
    public static final class KitBoxed {
        public static Intent prepare(Context c, String id, Boolean forceOpenGl) throws IOException { return null; }
    }
    public static final class KitActivity {
        public static Intent prepare(Activity c, String id, boolean forceOpenGl) throws IOException { return null; }
    }
    static void lookupLocks() throws Exception {
        check(FullDex3ds.canForceOpenGl(KitNew.class), "KitNew: lookup succeeds");
        check(!FullDex3ds.canForceOpenGl(KitOld.class), "KitOld: NoSuchMethodException, hidden");
        check(!FullDex3ds.canForceOpenGl(KitBoxed.class), "prepare(Context, String, Boolean) is not a match (boolean.class locked)");
        check(!FullDex3ds.canForceOpenGl(KitActivity.class), "prepare(Activity, String, boolean) is not a match (Context.class locked)");
        boolean threw = false;
        try { KitNew.class.getMethod("prepare", Context.class, String.class, Boolean.class); } catch (NoSuchMethodException x) { threw = true; }
        check(threw, "getMethod(..., Boolean.class) on KitNew: NoSuchMethodException");
        threw = false;
        try { KitNew.class.getMethod("prepare", Activity.class, String.class, boolean.class); } catch (NoSuchMethodException x) { threw = true; }
        check(threw, "getMethod(Activity.class, ...) on KitNew: NoSuchMethodException");
        Context c = new Context();
        check(FullDex3ds.prepareOpenGl(KitNew.class, c, ID).target == GameActivity.class, "prepareOpenGl(KitNew): GameActivity");
        IOException disk = new IOException("disk"); KitNew.fail = disk;
        try { FullDex3ds.prepareOpenGl(KitNew.class, c, ID); check(false, "IOException expected"); }
        catch (IOException x) { check(x == disk, "IOException(\"disk\") comes out itself, not InvocationTargetException"); check(("COULD NOT START THE GAME: " + x.getMessage()).equals("COULD NOT START THE GAME: disk"), "note: COULD NOT START THE GAME: disk"); }
        IllegalStateException rt = new IllegalStateException("rt"); KitNew.fail = rt;
        try { FullDex3ds.prepareOpenGl(KitNew.class, c, ID); check(false, "RuntimeException expected"); }
        catch (IllegalStateException x) { check(x == rt, "RuntimeException comes out itself"); }
        OutOfMemoryError oom = new OutOfMemoryError("oom"); KitNew.fail = oom;
        try { FullDex3ds.prepareOpenGl(KitNew.class, c, ID); check(false, "Error expected"); }
        catch (OutOfMemoryError x) { check(x == oom, "an Error is rethrown as itself (not made into a note)"); }
        KitNew.fail = null;
        threw = false;
        try { FullDex3ds.prepareOpenGl(KitOld.class, c, ID); } catch (NoSuchMethodException x) { threw = true; }
        check(threw, "prepareOpenGl(KitOld) never falls back to prepare(Context, String)");
    }
}
