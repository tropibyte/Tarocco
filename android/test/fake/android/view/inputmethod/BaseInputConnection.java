package android.view.inputmethod;
public class BaseInputConnection implements InputConnection { public BaseInputConnection(android.view.View v, boolean full) { } public boolean commitText(CharSequence t, int at) { return false; } public boolean deleteSurroundingText(int b, int a) { return false; } public boolean setComposingText(CharSequence t, int at) { return false; } }
