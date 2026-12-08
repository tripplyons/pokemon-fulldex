package android.content.res;
import java.io.*;
public class AssetManager {
    public String[] list(String path) throws IOException { return null; }
    public InputStream open(String path) throws IOException { throw new FileNotFoundException(path); }
}
