package android.net;
import java.io.File;
public class Uri {
    private final String path;
    private Uri(String path) { this.path = path; }
    public static Uri fromFile(File f) { return new Uri(f.getPath()); }
    public String getLastPathSegment() { return path; }
}
