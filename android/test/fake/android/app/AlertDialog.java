package android.app;
import android.content.DialogInterface.OnClickListener;
public class AlertDialog {
    public static class Builder {
        public String message = "";
        public android.view.View view;
        public final java.util.Map<String, Runnable> buttons = new java.util.LinkedHashMap<>();
        public Builder(android.content.Context c) { }
        public Builder setMessage(CharSequence m) { message = m.toString(); return this; }
        public Builder setCancelable(boolean b) { return this; }
        public Builder setView(android.view.View v) { view = v; return this; }
        private Builder add(CharSequence t, OnClickListener l, int k) { buttons.put(t.toString(), () -> l.onClick(null, k)); return this; }
        public Builder setPositiveButton(CharSequence t, OnClickListener l) { return add(t, l, -1); }
        public Builder setNegativeButton(CharSequence t, OnClickListener l) { return add(t, l, -2); }
        public Builder setNeutralButton(CharSequence t, OnClickListener l) { return add(t, l, -3); }
        public AlertDialog show() { synchronized (fake.Device.log) { fake.Device.dialog = this; fake.Device.log.add("dialog " + message + " " + buttons.keySet()); fake.Device.log.notifyAll(); } return null; }
    }
}
