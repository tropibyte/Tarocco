package android.app;
public class Activity extends android.content.Context {
    public android.content.Intent intent = new android.content.Intent();
    public android.view.View content;
    public boolean finished;
    protected void onCreate(android.os.Bundle b) { }
    protected void onResume() { }
    protected void onPause() { }
    protected void onDestroy() { }
    public android.content.Intent getIntent() { return intent; }
    public void setContentView(android.view.View v) { content = v; v.w = fake.Device.metrics.widthPixels; v.h = fake.Device.metrics.heightPixels; }
    public void startActivity(android.content.Intent i) { synchronized (fake.Device.log) { fake.Device.log.add("startActivity " + i.extras); fake.Device.log.notifyAll(); } }
    public boolean isFinishing() { return finished; }
    public void finish() { finished = true; }
}
