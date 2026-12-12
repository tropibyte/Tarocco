package android.view.inputmethod;
public interface InputConnection { boolean commitText(CharSequence t, int at); boolean deleteSurroundingText(int b, int a); boolean setComposingText(CharSequence t, int at); }
