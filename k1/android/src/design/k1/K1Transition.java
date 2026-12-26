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
    private final int fullDurationMs;

    public K1Transition(Rect bounds, int target, boolean slideFromTop, boolean opening) {
        this.slideFromTop = slideFromTop;
        source = new Rect(bounds);
        addTarget(target);
        setMode(opening ? MODE_IN : MODE_OUT);
        float[] curve;
        if (slideFromTop) {
            fullDurationMs = opening ? K1Tokens.slideInMs : K1Tokens.slideOutMs;
            curve = opening ? K1Tokens.slideInCurve : K1Tokens.slideOutCurve;
        } else {
            fullDurationMs = opening ? K1Tokens.openMs : K1Tokens.closeMs;
            curve = opening ? K1Tokens.openCurve : K1Tokens.closeCurve;
        }
        setDuration(fullDurationMs);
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
        if (!(view.getParent() instanceof View parent)) return null;
        // The root can already be partway through an entry. Its own screen
        // coordinates include that transform, so measure from the parent.
        int[] origin = new int[2];
        parent.getLocationOnScreen(origin);
        origin[0] += view.getLeft() - parent.getScrollX();
        origin[1] += view.getTop() - parent.getScrollY();
        if (!slideFromTop && !source.intersects(origin[0], origin[1],
                origin[0] + view.getWidth(), origin[1] + view.getHeight())) return null;
        float scale = slideFromTop ? 1f : Math.min(1f, Math.min((float) source.width() / view.getWidth(),
                (float) source.height() / view.getHeight()));
        float x = slideFromTop ? 0 : source.exactCenterX() - origin[0] - view.getWidth() / 2f;
        float y = slideFromTop ? -view.getHeight() : source.exactCenterY() - origin[1] - view.getHeight() / 2f;
        float startScale = opening ? scale : view.getScaleX();
        float startX = opening ? x : view.getTranslationX();
        float startY = opening ? y : view.getTranslationY();
        float endScale = opening ? 1 : scale;
        float endX = opening ? 0 : x;
        float endY = opening ? 0 : y;
        if (!opening) {
            float remaining = slideFromTop ? (startY - y) / view.getHeight()
                    : scale < 1 ? (startScale - scale) / (1 - scale) : 1;
            setDuration(Math.max(0, Math.round(Math.min(1, remaining) * fullDurationMs)));
        }
        ValueAnimator animator = ValueAnimator.ofFloat(0, 1);
        animator.addUpdateListener(frame -> {
            float t = frame.getAnimatedFraction();
            float zoom = startScale + t * (endScale - startScale);
            view.setScaleX(zoom);
            view.setScaleY(zoom);
            view.setTranslationX(startX + t * (endX - startX));
            view.setTranslationY(startY + t * (endY - startY));
        });
        return animator;
    }
}
