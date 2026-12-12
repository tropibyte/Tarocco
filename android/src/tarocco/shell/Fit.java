package tarocco.shell;

/** Where the card lies on the screen: as large as fits, in the middle. Plain arithmetic. */
final class Fit {
    final int left, top, width, height;
    final float scale;

    Fit(int cardW, int cardH, int screenW, int screenH) {
        float s = Math.min(screenW / (float) cardW, screenH / (float) cardH);
        scale = s;
        width = Math.round(cardW * s);
        height = Math.round(cardH * s);
        left = (screenW - width) / 2;
        top = (screenH - height) / 2;
    }

    /** Screen to card. Touches beside the card land on its edge, so that a drag can leave it. */
    int x(float sx, int cardW) { return clamp((int) Math.floor((sx - left) / scale), cardW); }
    int y(float sy, int cardH) { return clamp((int) Math.floor((sy - top) / scale), cardH); }
    private static int clamp(int v, int n) { return v < 0 ? 0 : v >= n ? n - 1 : v; }

    /** Sharp pictures need the stack to draw at the screen's own resolution; more than three times is wasted. */
    static int drawScale(int cardW, int cardH, int screenW, int screenH) {
        float s = Math.min(screenW / (float) cardW, screenH / (float) cardH);
        return s <= 1.25f ? 1 : s <= 2.5f ? 2 : 3;
    }
}
