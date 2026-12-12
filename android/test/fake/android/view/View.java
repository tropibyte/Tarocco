package android.view;
public class View {
    public int w, h;
    public View(android.content.Context c) { }
    public void setFocusable(boolean b) { }
    public void setFocusableInTouchMode(boolean b) { }
    public void setBackgroundColor(int c) { }
    public boolean requestFocus() { return true; }
    public void invalidate() { synchronized (fake.Device.log) { fake.Device.frames++; fake.Device.log.notifyAll(); } }
    public final int getWidth() { return w; }
    public final int getHeight() { return h; }
    protected void onDraw(android.graphics.Canvas c) { }
    public boolean onTouchEvent(MotionEvent e) { return false; }
    public boolean onKeyDown(int code, KeyEvent e) { return false; }
    public boolean onCheckIsTextEditor() { return false; }
    public android.view.inputmethod.InputConnection onCreateInputConnection(android.view.inputmethod.EditorInfo i) { return null; }
    public android.os.IBinder getWindowToken() { return null; }
    public void draw(android.graphics.Canvas c) { onDraw(c); }
}
