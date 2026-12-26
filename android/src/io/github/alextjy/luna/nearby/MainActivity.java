package io.github.alextjy.luna.nearby;

import design.k1.K1Views;

import android.app.Activity;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.style.TextAppearanceSpan;
import android.widget.Button;
import android.widget.TextView;

public final class MainActivity extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        K1.page(this, R.layout.main);
        ((TextView) findViewById(R.id.phone_name)).setText(Build.MODEL);
        destination(R.id.nearby, R.drawable.lock, getString(R.string.bluetooth_name), NearbyActivity.class);
        destination(R.id.shelf, R.drawable.shelf, String.join(" · ", getString(R.string.notes),
                getString(R.string.tasks), getString(R.string.files), getString(R.string.clipboard)), ShelfActivity.class);
        destination(R.id.remote, R.drawable.desktop, getString(R.string.tailscale), RemoteActivity.class);
    }

    private void destination(int id, int icon, String detail, Class<? extends Activity> target) {
        Button row = findViewById(id);
        K1Views.icon(row, icon, 32);
        SpannableStringBuilder label = new SpannableStringBuilder(row.getText()).append('\n');
        label.append(detail, new TextAppearanceSpan(this, R.style.K1Caption), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        row.setText(label);
        row.setOnClickListener(view -> K1Views.launch(this, view, new Intent(this, target)));
    }
}
