package tarocco.shell;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;

/**
 * Talks to a running stack over its --live protocol (Architecture.MD, section 8.4). Plain Java, no Android classes.
 * One event is sent at a time; the next goes out when the stack says READY. Mouse moves that pile up are merged.
 */
final class Link {
    interface Screen {
        void frame(int width, int height, int[] pixels);
        void note(String text);
        /** buttons is null for a question that wants text; reply with Link.reply. */
        void dialog(String prompt, String[] buttons, String initial);
        void editing(boolean on);
        void ended(int exitCode);
    }

    private final Process process;
    private final DataInputStream in;
    private final OutputStream out;
    private final Screen screen;
    private final ArrayDeque<String> queue = new ArrayDeque<>();
    private boolean ready, asking, closing;
    private int ticks;

    Link(List<String> command, Screen screen) throws IOException {
        this.screen = screen;
        List<String> c = new ArrayList<>(command);
        c.add("--live");
        process = new ProcessBuilder(c).start();
        in = new DataInputStream(new BufferedInputStream(process.getInputStream(), 1 << 16));
        out = process.getOutputStream();
        Thread t = new Thread(this::read, "stack");
        t.setDaemon(true);
        t.start();
        Thread e = new Thread(() -> { try { byte[] b = new byte[4096]; while (process.getErrorStream().read(b) >= 0) { } } catch (IOException x) { } }, "stack-errors");
        e.setDaemon(true);
        e.start();
    }

    private String line() throws IOException {
        ByteArrayOutputStream b = new ByteArrayOutputStream();
        for (;;) {
            int c = in.read();
            if (c < 0) return null;
            if (c == '\n') return new String(b.toByteArray(), StandardCharsets.UTF_8);
            b.write(c);
        }
    }

    private void read() {
        try {
            for (String l; (l = line()) != null; ) {
                if (l.startsWith("FRAME ")) {
                    String[] f = l.split(" ");
                    int w = Integer.parseInt(f[1]), h = Integer.parseInt(f[2]);
                    byte[] b = new byte[w * h * 3];
                    in.readFully(b);
                    int[] px = new int[w * h];
                    for (int i = 0, k = 0; i < px.length; i++, k += 3) px[i] = 0xFF000000 | (b[k] & 255) << 16 | (b[k + 1] & 255) << 8 | (b[k + 2] & 255);
                    screen.frame(w, h, px);
                } else if (l.equals("READY")) {
                    synchronized (this) { ready = true; pump(); notifyAll(); }
                } else if (l.startsWith("NOTE ")) screen.note(unescape(l.substring(5)));
                else if (l.startsWith("FOCUS ")) screen.editing(l.endsWith("1"));
                else if (l.startsWith("ASK ") || l.startsWith("ANSWER ")) {
                    boolean ask = l.startsWith("ASK ");
                    String[] f = l.substring(ask ? 4 : 7).split("\t", -1);
                    for (int i = 0; i < f.length; i++) f[i] = unescape(f[i]);
                    String[] buttons = new String[f.length - 1];
                    System.arraycopy(f, 1, buttons, 0, buttons.length);
                    synchronized (this) { asking = true; }
                    screen.dialog(f[0], ask ? null : buttons, ask && f.length > 1 ? f[1] : "");
                }
            }
        } catch (IOException e) { /* the stack has gone */ }
        int code = -1;
        try { code = process.waitFor(); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        synchronized (this) { closing = true; notifyAll(); }
        screen.ended(code);
    }

    private void write(String s) {
        try {
            out.write((s + "\n").getBytes(StandardCharsets.UTF_8));
            out.flush();
        } catch (IOException e) { closing = true; }
    }

    private void pump() {
        if (!ready || asking || closing) return;
        if (!queue.isEmpty()) { ready = false; write(queue.removeFirst()); }
        else if (ticks > 0) { ready = false; write("<tick n=\"" + Math.min(ticks, 600) + "\"/>"); ticks = 0; }
    }

    synchronized void event(String xml) {
        if (xml.startsWith("<mouse_move") && !queue.isEmpty() && queue.peekLast().startsWith("<mouse_move")) queue.removeLast();
        queue.addLast(xml);
        pump();
    }

    /** Time has passed; told to the stack when it is idle. */
    synchronized void tick(int n) { ticks += n; if (!asking) pump(); else ticks = 0; }

    synchronized void reply(String text) {
        if (!asking) return;
        asking = false;
        write("<reply>" + xml(text) + "</reply>");
    }

    /** Waits until everything sent so far has been handled. False when it takes too long, or a dialog is open. */
    synchronized boolean settle(long ms) {
        long end = System.currentTimeMillis() + ms;
        while (!closing && !(ready && queue.isEmpty())) {
            long left = end - System.currentTimeMillis();
            if (left <= 0 || asking) return false;
            try { wait(left); } catch (InterruptedException e) { Thread.currentThread().interrupt(); return false; }
        }
        return !closing;
    }

    synchronized boolean isAsking() { return asking; }

    void quit() {
        settle(2000);
        synchronized (this) { if (!asking) write("quit"); }
        try { out.close(); } catch (IOException e) { /* already closed */ }
    }

    /** Text as the content of an element or attribute. Line breaks and tabs become references, since an event is one line. */
    static String xml(String s) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < s.length(); ) {
            int c = s.codePointAt(i);
            i += Character.charCount(c);
            if (c == '&') b.append("&amp;"); else if (c == '<') b.append("&lt;"); else if (c == '>') b.append("&gt;"); else if (c == '"') b.append("&quot;"); else if (c == '\\') b.append("\\\\");
            else if (c == '\n' || c == '\t') b.append("&#").append(c).append(';');
            else if (c < 32 || (c >= 0xD800 && c < 0xE000) || c == 0xFFFE || c == 0xFFFF) { /* cannot be typed */ }
            else b.appendCodePoint(c);
        }
        return b.toString();
    }

    /** The stack writes \\u{a} for what would break a line, and \\\\ for a backslash. */
    static String unescape(String s) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c != '\\') { b.append(c); continue; }
            if (s.startsWith("\\u{", i)) { int e = s.indexOf('}', i); b.appendCodePoint(Integer.parseInt(s.substring(i + 3, e), 16)); i = e; }
            else { b.append('\\'); i++; }
        }
        return b.toString();
    }
}
