package android.util;
public class Log { public static int i(String tag, String m) { synchronized (fake.Device.log) { fake.Device.log.add(m); fake.Device.log.notifyAll(); } return 0; } }
