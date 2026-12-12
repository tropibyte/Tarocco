package android.widget;
public class EditText extends android.view.View { public String text = ""; public EditText(android.content.Context c) { super(c); } public void setText(CharSequence t) { text = t.toString(); } public Object getText() { return text; } }
