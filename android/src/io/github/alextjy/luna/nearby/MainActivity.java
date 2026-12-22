package io.github.alextjy.luna.nearby;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Insets;
import android.os.Bundle;
import android.view.WindowInsets;

public final class MainActivity extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setDecorFitsSystemWindows(false);
        setContentView(R.layout.main);
        findViewById(R.id.root).setOnApplyWindowInsetsListener((view, window) -> {
            Insets bars = window.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom);
            return window;
        });
        findViewById(R.id.nearby).setOnClickListener(view ->
                startActivity(new Intent(this, NearbyActivity.class)));
        findViewById(R.id.shelf).setOnClickListener(view ->
                startActivity(new Intent(this, ShelfActivity.class)));
        findViewById(R.id.remote).setOnClickListener(view ->
                startActivity(new Intent(this, RemoteActivity.class)));
    }
}
