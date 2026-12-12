package android.content.res;
public class Resources {
    public final java.util.List<String> names = new java.util.ArrayList<>(), values = new java.util.ArrayList<>();
    public void add(String n, String v) { names.add(n); values.add(v); }
    public int getIdentifier(String n, String type, String pkg) { return names.indexOf(n) + 1; }
    public String getString(int id) { return values.get(id - 1); }
    public android.util.DisplayMetrics getDisplayMetrics() { return fake.Device.metrics; }
}
