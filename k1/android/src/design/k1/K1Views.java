package design.k1;

import android.animation.ValueAnimator;
import android.app.Activity;
import android.app.ActivityOptions;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Rect;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.LayerDrawable;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.HorizontalScrollView;
import android.widget.TextView;

/** Common phone chrome and controls, including rows inflated after the activity is created. */
public final class K1Views {
    private K1Views() {}

    public enum Motion { NONE, WINDOW, TOP }

    public static void launch(Activity owner, View source, Intent destination) {
        Rect bounds = new Rect();
        if (!ValueAnimator.areAnimatorsEnabled() || !source.isAttachedToWindow() || !source.getLocalVisibleRect(bounds)) {
            destination.setSourceBounds(null);
            owner.startActivity(destination.addFlags(Intent.FLAG_ACTIVITY_NO_ANIMATION));
            return;
        }
        int[] location = new int[2];
        source.getLocationOnScreen(location);
        bounds.offset(location[0], location[1]);
        destination.setSourceBounds(bounds);
        owner.startActivity(destination, ActivityOptions.makeSceneTransitionAnimation(owner).toBundle());
    }

    public static int dp(Context context, int size) {
        return Math.round(context.getResources().getDisplayMetrics().density * size);
    }

    public static void page(Activity activity, int layout, int rootId, Motion motion) {
        Window window = activity.getWindow();
        window.setDecorFitsSystemWindows(false);
        // Install the decor first so its default transitions cannot replace
        // the explicit no-motion cases below.
        activity.setContentView(layout);
        View root = activity.findViewById(rootId);
        if (root instanceof ViewGroup group) group.setTransitionGroup(true);
        window.setExitTransition(null);
        window.setReenterTransition(null);
        Rect source = activity.getIntent().getSourceBounds();
        if (motion != Motion.NONE && source != null && !source.isEmpty() && ValueAnimator.areAnimatorsEnabled()) {
            boolean top = motion == Motion.TOP;
            K1Transition enter = new K1Transition(source, rootId, top, true);
            // Keep the launching page visible around the moving surface. Only
            // the root view paints the paper and the system bar background.
            window.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            window.setTransitionBackgroundFadeDuration(enter.getDuration());
            window.setEnterTransition(enter);
            window.setReturnTransition(new K1Transition(source, rootId, top, false));
        } else {
            window.setEnterTransition(null);
            window.setReturnTransition(null);
        }
        LayerDrawable paper = new LayerDrawable(new Drawable[]{
                new ColorDrawable(K1Tokens.paper), new ColorDrawable(K1Tokens.phoneSky)
        });
        paper.setLayerGravity(1, Gravity.TOP | Gravity.FILL_HORIZONTAL);
        root.setBackground(paper);
        root.setOnApplyWindowInsetsListener((view, windowInsets) -> {
            Insets safe = windowInsets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            paper.setLayerHeight(1, safe.top);
            view.setPadding(safe.left, safe.top, safe.right, safe.bottom);
            return windowInsets;
        });
    }

    private static Drawable artwork(Context context, int resource, int size) {
        // Keep the source pixels for artwork drawn larger than its intrinsic dp size.
        Drawable image = context.getResources().getDrawableForDensity(resource,
                DisplayMetrics.DENSITY_XXXHIGH, context.getTheme());
        int pixels = dp(context, size);
        image.setBounds(0, 0, pixels, pixels);
        return image;
    }

    public static void icon(TextView view, int resource, int size) {
        view.setCompoundDrawablesRelative(artwork(view.getContext(), resource, size), null, null, null);
    }

    public static void emptyIcon(TextView message, int icon) {
        Drawable image = artwork(message.getContext(), icon, K1Tokens.touch);
        message.setCompoundDrawablesRelative(null, image, null, null);
    }

    public static Button stackedTab(Context context, int style, int label, int icon) {
        Button button = new Button(context, null, 0, style);
        button.setText(label);
        button.setCompoundDrawablesRelative(null, artwork(context, icon, K1Tokens.pad), null, null);
        return button;
    }

    public static void select(Button button, boolean selected, int font) {
        button.setSelected(selected);
        button.setTypeface(button.getResources().getFont(font),
                selected ? android.graphics.Typeface.BOLD : android.graphics.Typeface.NORMAL);
    }

    public static void reveal(HorizontalScrollView strip, View selected) {
        strip.post(() -> strip.scrollTo(selected.getLeft() - (strip.getWidth() - selected.getWidth()) / 2, 0));
    }

    public static AlertDialog.Builder dialog(Activity owner, int title, int icon, int titleStyle, int background) {
        TextView heading = new TextView(owner, null, 0, titleStyle);
        heading.setText(title);
        heading.setBackgroundResource(background);
        heading.setMinHeight(dp(owner, K1Tokens.touch));
        heading.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        int pad = dp(owner, K1Tokens.inset);
        heading.setPadding(pad, pad, pad, pad);
        heading.setCompoundDrawablePadding(dp(owner, K1Tokens.gap));
        icon(heading, icon, K1Tokens.pad);
        return new AlertDialog.Builder(owner).setTitle(title).setCustomTitle(heading);
    }
}
