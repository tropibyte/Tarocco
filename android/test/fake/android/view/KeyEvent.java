package android.view;
public class KeyEvent {
    public static final int KEYCODE_DPAD_UP = 19, KEYCODE_DPAD_DOWN = 20, KEYCODE_DPAD_LEFT = 21, KEYCODE_DPAD_RIGHT = 22, KEYCODE_A = 29, KEYCODE_TAB = 61, KEYCODE_ENTER = 66, KEYCODE_DEL = 67, KEYCODE_ESCAPE = 111, KEYCODE_FORWARD_DEL = 112, KEYCODE_MOVE_HOME = 122, KEYCODE_MOVE_END = 123, KEYCODE_NUMPAD_ENTER = 160;
    final int c; final boolean shift, ctrl;
    public KeyEvent(int c, boolean shift, boolean ctrl) { this.c = c; this.shift = shift; this.ctrl = ctrl; }
    public int getUnicodeChar() { return c; }
    public boolean isShiftPressed() { return shift; }
    public boolean isCtrlPressed() { return ctrl; }
}
