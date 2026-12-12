package tarocco.shell;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import java.io.File;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * One stack on the screen. The stack is a program of its own, packed as lib/ABI/libstack_NAME.so; this class starts it and passes events and pictures.
 * When the app goes to the background the stack saves an image of itself, and continues from it the next time.
 */
public class StackActivity extends Activity implements Link.Screen {
    static final String EXTRA = "stack";
    private static final int TICK_MS = 100, TICKS = 6;       // sixty per second, six at a time
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable clock = new Runnable() { @Override public void run() { if (link != null) { link.tick(TICKS); ui.postDelayed(this, TICK_MS); } } };
    private StackView view;
    private Link link;
    private String name;
    private boolean resumed, triedImage;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        name = getIntent().getStringExtra(EXTRA);
        if (name == null) name = getString(getResources().getIdentifier("first_stack", "string", getPackageName()));
        int[] size = cardSize(name);
        int sw = getResources().getDisplayMetrics().widthPixels, sh = getResources().getDisplayMetrics().heightPixels;
        view = new StackView(this, Fit.drawScale(size[0], size[1], sw, sh));
        setContentView(view);
        view.requestFocus();
        start(Fit.drawScale(size[0], size[1], sw, sh), true);
    }

    /** Width and height of a stack's first card, recorded when the app was packed. */
    private int[] cardSize(String n) {
        int id = getResources().getIdentifier("size_" + n, "string", getPackageName());
        String[] f = (id == 0 ? "800x600" : getString(id)).split("x");
        return new int[] {Integer.parseInt(f[0]), Integer.parseInt(f[1])};
    }

    private File image() { return new File(getFilesDir(), name + "/auto.taroimage"); }

    private void start(int scale, boolean fromImage) {
        File dir = new File(getFilesDir(), name);
        dir.mkdirs();
        List<String> c = new ArrayList<>();
        c.add(getApplicationInfo().nativeLibraryDir + "/libstack_" + name + ".so");
        c.add("--scale");
        c.add(Integer.toString(scale));
        c.add("--images");
        c.add(dir.getPath());
        triedImage = fromImage && image().exists();
        if (triedImage) { c.add("--load"); c.add(image().getPath()); }
        else { c.add("--date"); c.add(new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss", Locale.ROOT).format(new Date())); }
        try {
            link = new Link(c, this);
            view.link = link;
        } catch (IOException e) { fail("The stack cannot be started: " + e.getMessage()); }
    }

    private void fail(String why) { new AlertDialog.Builder(this).setMessage(why).setCancelable(false).setPositiveButton("OK", (d, b) -> finish()).show(); }

    @Override protected void onResume() { super.onResume(); resumed = true; ui.postDelayed(clock, TICK_MS); }

    @Override protected void onPause() {
        super.onPause();
        resumed = false;
        ui.removeCallbacks(clock);
        if (link != null && !link.isAsking()) { link.event("<save name=\"auto\"/>"); link.settle(3000); }
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        Link l = link;
        link = null;
        view.link = null;
        if (l != null) l.quit();
    }

    // ---- from the stack, on its own thread ----
    @Override public void frame(int w, int h, int[] px) { ui.post(() -> view.show(w, h, px)); }

    @Override public void note(String text) {
        Log.i("tarocco", name + ": " + text);
        if (text.startsWith("> open ")) {                   // a shelf opens other stacks of the same app
            String other = text.substring(7).trim();
            ui.post(() -> { if (new File(getApplicationInfo().nativeLibraryDir, "libstack_" + other + ".so").exists()) startActivity(new Intent(this, StackActivity.class).putExtra(EXTRA, other)); });
        }
    }

    @Override public void editing(boolean on) {
        ui.post(() -> {
            InputMethodManager m = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
            if (on) { view.requestFocus(); m.showSoftInput(view, 0); } else m.hideSoftInputFromWindow(view.getWindowToken(), 0);
        });
    }

    @Override public void dialog(String prompt, String[] buttons, String initial) {
        ui.post(() -> {
            Link l = link;
            if (l == null || isFinishing()) return;
            AlertDialog.Builder b = new AlertDialog.Builder(this).setCancelable(false);
            if (buttons == null) {
                EditText t = new EditText(this);
                t.setText(initial);
                b.setMessage(prompt).setView(t).setPositiveButton("OK", (d, k) -> l.reply(t.getText().toString()));
            } else {                                         // answer() has one to three buttons, and so has an Android dialog
                b.setMessage(prompt).setPositiveButton(buttons[0], (d, k) -> l.reply(buttons[0]));
                if (buttons.length > 1) b.setNegativeButton(buttons[1], (d, k) -> l.reply(buttons[1]));
                if (buttons.length > 2) b.setNeutralButton(buttons[2], (d, k) -> l.reply(buttons[2]));
            }
            b.show();
        });
    }

    @Override public void ended(int code) {
        ui.post(() -> {
            if (link == null) return;                        // we asked for it
            if (code == 5 && triedImage) {                   // the image belongs to an older version of the stack: begin afresh
                Log.i("tarocco", name + ": the saved image does not fit this version");
                image().delete();
                int[] s = cardSize(name);
                start(Fit.drawScale(s[0], s[1], getResources().getDisplayMetrics().widthPixels, getResources().getDisplayMetrics().heightPixels), false);
            } else fail("The stack has stopped (" + code + ").");
        });
    }
}
