package android.os;
public class Handler {
    public Handler(Looper l) { }
    public boolean post(Runnable r) { fake.Device.ui.execute(r); return true; }
    public boolean postDelayed(Runnable r, long ms) { fake.Device.ui.schedule(() -> { if (!fake.Device.removed.contains(r)) r.run(); }, ms, java.util.concurrent.TimeUnit.MILLISECONDS); fake.Device.removed.remove(r); return true; }
    public void removeCallbacks(Runnable r) { fake.Device.removed.add(r); }
}
