package android.view;
public class MotionEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3, ACTION_POINTER_DOWN = 5, ACTION_POINTER_UP = 6;
    final int action; final float x, y;
    public MotionEvent(int a, float x, float y) { action = a; this.x = x; this.y = y; }
    public int getActionMasked() { return action; }
    public float getX() { return x; }
    public float getY() { return y; }
}
