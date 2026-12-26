package io.github.alextjy.luna.nearby;

import android.app.Activity;
import android.app.AlertDialog;
import android.widget.Button;

import design.k1.K1Views;
import design.k1.K1Views.Motion;

/** Connect the shared controls to this application's resource IDs and destinations. */
final class K1 {
    private K1() {}

    static void page(Activity activity, int layout) {
        Motion motion = layout == R.layout.main ? Motion.NONE : layout == R.layout.shelf ? Motion.TOP : Motion.WINDOW;
        K1Views.page(activity, layout, R.id.root, motion);
    }

    static void select(Button button, boolean selected) {
        K1Views.select(button, selected, R.font.k1_sans);
    }

    static AlertDialog.Builder dialog(Activity owner, int title, int icon) {
        return K1Views.dialog(owner, title, icon, R.style.K1BarTitle, R.drawable.k1_titlebar);
    }
}
