package android.content;
public class Context {
    public static final String INPUT_METHOD_SERVICE = "input_method";
    public android.content.pm.ApplicationInfo getApplicationInfo() { return fake.Device.info; }
    public java.io.File getFilesDir() { return fake.Device.files; }
    public android.content.res.Resources getResources() { return fake.Device.resources; }
    public String getPackageName() { return "tarocco.app"; }
    public Object getSystemService(String n) { return fake.Device.keyboard; }
    public final String getString(int id) { return fake.Device.resources.getString(id); }
}
