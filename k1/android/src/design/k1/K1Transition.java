package design.k1;

import android.animation.Animator;
import android.animation.ValueAnimator;
import android.graphics.Rect;
import android.transition.TransitionValues;
import android.transition.Visibility;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.PathInterpolator;

/** A single progress value drives the whole surface, keeping its aspect ratio throughout. */
public final class K1Transition extends Visibility {
    private final Rect source;
    private final boolean slideFromTop;

    public K1Transition(Rect bounds, int target, boolean slideFromTop, boolean opening) {
        this.slideFromTop = slideFromTop;
        source = new Rect(bounds);
        addTarget(target);
        setMode(opening ? MODE_IN : MODE_OUT);
        float[] curve;
        if (slideFromTop) {
            setDuration(opening ? K1Tokens.slideInMs : K1Tokens.slideOutMs);
            curve = opening ? K1Tokens.slideInCurve : K1Tokens.slideOutCurve;
        } else {
            setDuration(opening ? K1Tokens.openMs : K1Tokens.closeMs);
            curve = opening ? K1Tokens.openCurve : K1Tokens.closeCurve;
        }
        setInterpolator(new PathInterpolator(curve[0], curve[1], curve[2], curve[3]));
    }

    @Override public Animator onAppear(ViewGroup parent, View view, TransitionValues start, TransitionValues end) {
        return motion(view, true);
    }

    @Override public Animator onDisappear(ViewGroup parent, View view, TransitionValues start, TransitionValues end) {
        return motion(view, false);
    }

    private Animator motion(View view, boolean opening) {
        if (!ValueAnimator.areAnimatorsEnabled() || view.getWidth() == 0 || view.getHeight() == 0) return null;
        int[] origin = new int[2];
        view.getLocationOnScreen(origin);
        float scale = slideFromTop ? 1f : Math.min(1f, Math.min((float) source.width() / view.getWidth(),
                (float) source.height() / view.getHeight()));
        float x = slideFromTop ? 0 : source.exactCenterX() - origin[0] - view.getWidth() / 2f;
        float y = slideFromTop ? -view.getHeight() : source.exactCenterY() - origin[1] - view.getHeight() / 2f;
        ValueAnimator animator = ValueAnimator.ofFloat(opening ? 1 : 0, opening ? 0 : 1);
        animator.addUpdateListener(frame -> {
            float distance = (float) frame.getAnimatedValue();
            float zoom = 1 - distance * (1 - scale);
            view.setScaleX(zoom);
            view.setScaleY(zoom);
            view.setTranslationX(distance * x);
            view.setTranslationY(distance * y);
        });
        return animator;
    }
}
