package android.app;
import android.content.Intent;
import java.util.ArrayList;
public class Activity extends android.content.Context {
    public final ArrayList<Intent> started = new ArrayList<>();
    public final ArrayList<Integer> requests = new ArrayList<>();
    public void runOnUiThread(Runnable r) { r.run(); }
    public void startActivityForResult(Intent intent, int request) { started.add(intent); requests.add(request); }
}
