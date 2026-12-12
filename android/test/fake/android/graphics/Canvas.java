package android.graphics;
public class Canvas { public Bitmap drawn; public Rect where; public void drawBitmap(Bitmap b, Rect s, Rect d, Paint p) { drawn = b; where = d; } }
