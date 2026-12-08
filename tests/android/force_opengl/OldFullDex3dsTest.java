package io.github.mamesj.omeganx;

/** #323: an app whose FullDex3ds has no canForceOpenGl (FullDex before #323, any kit): GameActivity's
 *  call3ds catches the NoSuchMethodException and gives null, so threeDsCanForceOpenGl is false. */
public class OldFullDex3dsTest {
    static Object call3ds(String method, Class<?>[] types, Object... args) { // (GameActivity.call3ds, verbatim)
        try { return Class.forName("io.github.mamesj.omeganx.FullDex3ds").getMethod(method, types).invoke(null, args); }
        catch (Throwable missing) { return null; }
    }
    public static void main(String[] args) {
        boolean gl = Boolean.TRUE.equals(call3ds("canForceOpenGl", new Class<?>[0]));
        if (gl) throw new AssertionError("old FullDex3ds must not offer Launch With OpenGL");
        System.out.println("PASS old FullDex3ds: threeDsCanForceOpenGl is false, the row is hidden");
    }
}
