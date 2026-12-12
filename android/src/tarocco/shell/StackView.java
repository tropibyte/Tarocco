package tarocco.shell;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;

/** Shows the card and turns touches and typing into events. Knows nothing about buttons or fields: the stack draws everything. */
final class StackView extends View {
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final int draw;                 // pixels per card unit in the pictures we receive
    private Bitmap picture;
    private int cardW = 1, cardH = 1;
    private boolean down, scrolling;
    private float scrollY;
    Link link;

    StackView(Context c, int drawScale) {
        super(c);
        draw = drawScale;
        setFocusable(true);
        setFocusableInTouchMode(true);
        setBackgroundColor(0xFF101418);
    }

    void show(int w, int h, int[] px) {
        if (picture == null || picture.getWidth() != w || picture.getHeight() != h) picture = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        picture.setPixels(px, 0, w, 0, 0, w, h);
        cardW = w / draw;
        cardH = h / draw;
        invalidate();
    }

    private Fit fit() { return new Fit(cardW, cardH, getWidth(), getHeight()); }

    @Override protected void onDraw(Canvas canvas) {
        if (picture == null) return;
        Fit f = fit();
        canvas.drawBitmap(picture, null, new Rect(f.left, f.top, f.left + f.width, f.top + f.height), paint);
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (link == null || picture == null) return false;
        Fit f = fit();
        String at = " x=\"" + f.x(e.getX(), cardW) + "\" y=\"" + f.y(e.getY(), cardH) + "\"";
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                down = true;
                link.event("<mouse_down" + at + "/>");
                break;
            case MotionEvent.ACTION_POINTER_DOWN:            // a second finger scrolls; the press of the first is taken back outside the card
                if (down) { down = false; link.event("<mouse_up x=\"-1\" y=\"-1\"/>"); }
                scrolling = true;
                scrollY = e.getY();
                break;
            case MotionEvent.ACTION_MOVE:
                if (scrolling) { int n = Math.round((scrollY - e.getY()) / f.scale); if (n != 0) { scrollY = e.getY(); link.event("<wheel" + at + " n=\"" + n + "\"/>"); } }
                else if (down) link.event("<mouse_move" + at + "/>");
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                if (down) { link.event(e.getActionMasked() == MotionEvent.ACTION_UP ? "<mouse_up" + at + "/>" : "<mouse_up x=\"-1\" y=\"-1\"/>"); link.event("<mouse_move x=\"-1\" y=\"-1\"/>"); }     // a finger does not hover
                down = scrolling = false;
                break;
            default:
                break;
        }
        return true;
    }

    void type(CharSequence text) { if (text.length() > 0 && link != null) link.event("<type>" + Link.xml(text.toString()) + "</type>"); }

    private static String keyName(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_NUMPAD_ENTER: return "return";
            case KeyEvent.KEYCODE_TAB: return "tab";
            case KeyEvent.KEYCODE_DEL: return "backspace";
            case KeyEvent.KEYCODE_FORWARD_DEL: return "delete";
            case KeyEvent.KEYCODE_DPAD_LEFT: return "left";
            case KeyEvent.KEYCODE_DPAD_RIGHT: return "right";
            case KeyEvent.KEYCODE_DPAD_UP: return "up";
            case KeyEvent.KEYCODE_DPAD_DOWN: return "down";
            case KeyEvent.KEYCODE_MOVE_HOME: return "home";
            case KeyEvent.KEYCODE_MOVE_END: return "end";
            case KeyEvent.KEYCODE_ESCAPE: return "escape";
            default: return null;
        }
    }

    @Override public boolean onKeyDown(int code, KeyEvent e) {
        if (link == null) return false;
        String name = keyName(code);
        if (name == null && code == KeyEvent.KEYCODE_A && e.isCtrlPressed()) name = "select_all";
        if (name != null) { link.event("<key name=\"" + name + "\"" + (e.isShiftPressed() ? " shift=\"true\"" : "") + "/>"); return true; }
        int c = e.getUnicodeChar();
        if (c == 0 || e.isCtrlPressed()) return super.onKeyDown(code, e);
        type(new String(Character.toChars(c)));
        return true;
    }

    @Override public boolean onCheckIsTextEditor() { return true; }

    @Override public InputConnection onCreateInputConnection(EditorInfo info) {
        info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD;     // the keyboard sends plain characters
        info.imeOptions = EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI;
        return new BaseInputConnection(this, false) {
            @Override public boolean commitText(CharSequence t, int at) { type(t); return true; }
            @Override public boolean setComposingText(CharSequence t, int at) { return true; }
            @Override public boolean deleteSurroundingText(int before, int after) {
                for (int i = 0; i < before; i++) link.event("<key name=\"backspace\"/>");
                for (int i = 0; i < after; i++) link.event("<key name=\"delete\"/>");
                return true;
            }
        };
    }
}
