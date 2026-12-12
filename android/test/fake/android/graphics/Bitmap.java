package android.graphics;
public class Bitmap {
    public enum Config { ARGB_8888 }
    public int w, h; public int[] px;
    public static Bitmap createBitmap(int w, int h, Config c) { Bitmap b = new Bitmap(); b.w = w; b.h = h; return b; }
    public int getWidth() { return w; }
    public int getHeight() { return h; }
    public void setPixels(int[] p, int off, int stride, int x, int y, int ww, int hh) { px = p.clone(); }
}
