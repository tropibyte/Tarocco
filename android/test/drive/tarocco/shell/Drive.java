package tarocco.shell;

import android.graphics.Canvas;
import android.view.KeyEvent;
import android.view.MotionEvent;
import fake.Device;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;

/** Runs the real StackActivity on the fake device and obeys a script: one command per line, see run(). Prints what happened. */
public final class Drive {
    static StackActivity a;
    static <T> T onUi(Callable<T> c) throws Exception { return Device.ui.submit(c).get(30, TimeUnit.SECONDS); }
    static void touch(int action, String[] w) throws Exception { onUi(() -> a.content.onTouchEvent(new MotionEvent(action, Float.parseFloat(w[1]), Float.parseFloat(w[2])))); }
    static Link link() throws Exception { java.lang.reflect.Field f = StackActivity.class.getDeclaredField("link"); f.setAccessible(true); return (Link) f.get(a); }
    static void settle() throws Exception { onUi(() -> null); Link l = link(); if (l != null && !l.settle(60000) && !l.isAsking()) System.out.println("!! did not settle"); Thread.sleep(30); onUi(() -> null); }
    static boolean seen(String s, int from) { synchronized (Device.log) { for (int i = from; i < Device.log.size(); i++) if (Device.log.get(i).startsWith(s)) return true; return false; } }
    static void open(String stack) throws Exception {
        a = new StackActivity();
        if (stack != null) a.intent.putExtra("stack", stack);
        onUi(() -> { a.onCreate(null); a.onResume(); return null; });
    }

    public static void main(String[] args) throws Exception {
        Device.info.nativeLibraryDir = args[0];
        Device.files = new File(args[1]);
        Device.metrics.widthPixels = Integer.parseInt(args[2].split("x")[0]);
        Device.metrics.heightPixels = Integer.parseInt(args[2].split("x")[1]);
        Device.resources.add("app_name", "Test");
        for (int i = 3; i < args.length; i++) Device.resources.add(args[i].split("=")[0], args[i].split("=")[1]);
        int shown = 0, from = 0;                             // await looks at everything since the last command that did something
        BufferedReader in = new BufferedReader(new InputStreamReader(System.in, StandardCharsets.UTF_8));
        for (String next; (next = in.readLine()) != null; ) {
            final String l = next;
            String[] w = l.split(" ");
            if (!w[0].equals("await") && !w[0].equals("settle")) from = shown;
            switch (w[0]) {
                case "open": open(w.length > 1 ? w[1] : null); break;
                case "down": touch(MotionEvent.ACTION_DOWN, w); break;
                case "move": touch(MotionEvent.ACTION_MOVE, w); break;
                case "up": touch(MotionEvent.ACTION_UP, w); break;
                case "cancel": touch(MotionEvent.ACTION_CANCEL, w); break;
                case "second": touch(MotionEvent.ACTION_POINTER_DOWN, w); break;
                case "tap": touch(MotionEvent.ACTION_DOWN, w); touch(MotionEvent.ACTION_UP, w); break;
                case "key": onUi(() -> a.content.onKeyDown(Integer.parseInt(w[1]), new KeyEvent(Integer.parseInt(w[2]), l.contains("shift"), l.contains("ctrl")))); break;
                case "commit": onUi(() -> a.content.onCreateInputConnection(new android.view.inputmethod.EditorInfo()).commitText(l.substring(7).replace("\\n", "\n"), 1)); break;
                case "erase": onUi(() -> a.content.onCreateInputConnection(new android.view.inputmethod.EditorInfo()).deleteSurroundingText(Integer.parseInt(w[1]), 0)); break;
                case "press": onUi(() -> { Runnable r = Device.dialog.buttons.get(l.substring(6)); if (r == null) System.out.println("!! no button " + l.substring(6)); else r.run(); return null; }); break;
                case "fill": onUi(() -> { ((android.widget.EditText) Device.dialog.view).setText(l.substring(5)); return null; }); break;
                case "await": { long end = System.currentTimeMillis() + 30000; while (!seen(l.substring(6), from) && System.currentTimeMillis() < end) Thread.sleep(10); if (!seen(l.substring(6), from)) System.out.println("!! never saw " + l.substring(6)); break; }
                case "sleep": Thread.sleep(Long.parseLong(w[1])); break;
                case "settle": settle(); break;
                case "pause": onUi(() -> { a.onPause(); return null; }); break;
                case "resume": onUi(() -> { a.onResume(); return null; }); break;
                case "destroy": onUi(() -> { a.onDestroy(); return null; }); break;
                case "screen": {
                    settle();
                    Canvas c = new Canvas();
                    onUi(() -> { a.content.draw(c); return null; });
                    byte[] b = new byte[c.drawn.px.length * 3];
                    for (int i = 0; i < c.drawn.px.length; i++) { b[3 * i] = (byte) (c.drawn.px[i] >> 16); b[3 * i + 1] = (byte) (c.drawn.px[i] >> 8); b[3 * i + 2] = (byte) c.drawn.px[i]; }
                    Files.write(Paths.get(w[1]), b);
                    System.out.println("screen " + c.drawn.w + "x" + c.drawn.h + " at " + c.where.left + "," + c.where.top + "," + c.where.right + "," + c.where.bottom);
                    break;
                }
                default: System.out.println("!! unknown command " + l);
            }
            synchronized (Device.log) { for (; shown < Device.log.size(); shown++) System.out.println("- " + Device.log.get(shown)); }
        }
        System.exit(0);
    }
}
