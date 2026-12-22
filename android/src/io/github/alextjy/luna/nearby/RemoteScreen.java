package io.github.alextjy.luna.nearby;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.util.AttributeSet;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

public final class RemoteScreen extends View {
    private final RectF bounds = new RectF();
    private final Paint filter = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final int slop;
    private final float wheel;
    private Bitmap image;
    private RemoteClient client;
    private int frame;
    private float startX, startY, lastX, lastY, scrollY;
    private boolean dragging, held, scrolling, touching;
    private final Runnable rightClick = () -> {
        held = true;
        pointer("right", startX, startY);
        performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS);
    };

    public RemoteScreen(Context context, AttributeSet attributes) {
        super(context, attributes);
        slop = ViewConfiguration.get(context).getScaledTouchSlop();
        wheel = getResources().getDisplayMetrics().density * 28;
        setFocusable(true);
    }

    void reset(RemoteClient client, int frame) {
        cancel();
        this.client = client;
        this.frame = frame;
        image = null;
        bounds.setEmpty();
        invalidate();
    }

    void patch(int width, int height, int x, int y, Bitmap part) {
        if (image == null || image.getWidth() != width || image.getHeight() != height) {
            image = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
            fit();
        }
        new Canvas(image).drawBitmap(part, x, y, null);
        invalidate();
    }

    private void fit() {
        if (image == null) return;
        float scale = Math.min((float) getWidth() / image.getWidth(), (float) getHeight() / image.getHeight());
        float left = (getWidth() - scale * image.getWidth()) / 2;
        float top = (getHeight() - scale * image.getHeight()) / 2;
        bounds.set(left, top, getWidth() - left, getHeight() - top);
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        cancel();
        fit();
    }

    @Override protected void onDraw(Canvas canvas) {
        if (image != null) canvas.drawBitmap(image, null, bounds, filter);
    }

    private void pointer(String kind, float x, float y) {
        if (client == null || bounds.isEmpty()) return;
        int horizontal = Math.round((x - bounds.left) * 10000 / bounds.width());
        int vertical = Math.round((y - bounds.top) * 10000 / bounds.height());
        client.send("pointer", "kind", kind, "frame", frame,
                "x", Math.max(0, Math.min(10000, horizontal)), "y", Math.max(0, Math.min(10000, vertical)));
    }

    private void cancel() {
        removeCallbacks(rightClick);
        if (dragging) pointer("release", lastX, lastY);
        dragging = scrolling = held = touching = false;
    }

    @Override public boolean performClick() {
        super.performClick();
        pointer("tap", touching ? lastX : bounds.centerX(), touching ? lastY : bounds.centerY());
        return true;
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        lastX = event.getX();
        lastY = event.getY();
        if (action == MotionEvent.ACTION_DOWN) {
            if (!bounds.contains(lastX, lastY)) return false;
            touching = true;
            startX = lastX;
            startY = lastY;
            postDelayed(rightClick, ViewConfiguration.getLongPressTimeout());
            return true;
        }
        if (!touching) return false;
        if (action == MotionEvent.ACTION_POINTER_DOWN && !dragging) {
            removeCallbacks(rightClick);
            scrolling = true;
            scrollY = lastY;
        } else if (action == MotionEvent.ACTION_MOVE && !held) {
            if (scrolling) {
                if (event.getPointerCount() > 1 && Math.abs(lastY - scrollY) > wheel) {
                    pointer(lastY < scrollY ? "down" : "up", startX, startY);
                    scrollY = lastY;
                }
            } else {
                if (!dragging && Math.hypot(lastX - startX, lastY - startY) >= slop) {
                    removeCallbacks(rightClick);
                    dragging = true;
                    pointer("press", startX, startY);
                }
                if (dragging) pointer("move", lastX, lastY);
            }
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            if (action == MotionEvent.ACTION_UP && !dragging && !held && !scrolling) performClick();
            cancel();
        }
        return true;
    }
}
