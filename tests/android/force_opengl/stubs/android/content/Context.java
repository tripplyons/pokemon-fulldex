package android.content;
import java.io.File;
/** (Test stub: only what Oras and FullDex3ds use. Not Android's.) */
public class Context {
    public File filesDir, externalDir;
    public String packageName = "io.github.mamesj.pokemonds";
    public final android.content.pm.ApplicationInfo info = new android.content.pm.ApplicationInfo();
    public File getFilesDir() { return filesDir; }
    public File getExternalFilesDir(String type) { return externalDir; }
    public String getPackageName() { return packageName; }
    public android.content.pm.ApplicationInfo getApplicationInfo() { return info; }
    public android.content.res.AssetManager getAssets() { return new android.content.res.AssetManager(); }
    public ContentResolver getContentResolver() { return new ContentResolver(); }
    public ComponentName startForegroundService(Intent service) { return null; }
}
