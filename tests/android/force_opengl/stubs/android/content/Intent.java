package android.content;
import java.util.HashMap;
public class Intent {
    public final Class<?> target;
    public final HashMap<String, String> extras = new HashMap<>();
    public Intent() { target = null; }
    public Intent(Context context, Class<?> cls) { target = cls; }
    public Intent putExtra(String key, String value) { extras.put(key, value); return this; }
    public String getStringExtra(String key) { return extras.get(key); }
}
