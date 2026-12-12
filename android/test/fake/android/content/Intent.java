package android.content;
public class Intent {
    public final java.util.Map<String, String> extras = new java.util.HashMap<>();
    public Intent() { }
    public Intent(Context c, Class<?> k) { }
    public Intent putExtra(String k, String v) { extras.put(k, v); return this; }
    public String getStringExtra(String k) { return extras.get(k); }
}
