package fake;
import java.util.*;
import java.util.concurrent.*;
/** What the shell sees of the phone. One thread plays the main thread. */
public final class Device {
    public static final android.content.pm.ApplicationInfo info = new android.content.pm.ApplicationInfo();
    public static final android.content.res.Resources resources = new android.content.res.Resources();
    public static final android.util.DisplayMetrics metrics = new android.util.DisplayMetrics();
    public static final android.view.inputmethod.InputMethodManager keyboard = new android.view.inputmethod.InputMethodManager();
    public static final ScheduledExecutorService ui = Executors.newSingleThreadScheduledExecutor(r -> { Thread t = new Thread(r, "ui"); t.setDaemon(true); return t; });
    public static final Set<Runnable> removed = ConcurrentHashMap.newKeySet();
    public static final List<String> log = new ArrayList<>();
    public static java.io.File files;
    public static android.app.AlertDialog.Builder dialog;
    public static int frames;
    public static void say(String s) { synchronized (log) { log.add(s); log.notifyAll(); } }
}
