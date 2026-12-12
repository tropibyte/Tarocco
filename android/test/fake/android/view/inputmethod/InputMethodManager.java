package android.view.inputmethod;
public class InputMethodManager { public boolean showSoftInput(android.view.View v, int f) { fake.Device.say("keyboard on"); return true; } public boolean hideSoftInputFromWindow(android.os.IBinder b, int f) { fake.Device.say("keyboard off"); return true; } }
