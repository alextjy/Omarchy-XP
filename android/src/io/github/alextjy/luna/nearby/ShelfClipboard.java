package io.github.alextjy.luna.nearby;

import android.app.AlertDialog;
import android.content.BroadcastReceiver;
import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.net.ConnectivityManager;
import android.os.PersistableBundle;
import android.view.View;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.Button;
import android.widget.EditText;
import android.widget.Switch;
import android.widget.Toast;

import java.io.IOException;
import java.nio.CharBuffer;
import java.nio.charset.CharacterCodingException;

import static java.nio.charset.StandardCharsets.UTF_8;

/** One foreground grant. All clipboard access and listener changes run on the UI thread. */
final class ShelfClipboard implements ClipboardManager.OnPrimaryClipChangedListener {
    private static final String FROM_DESKTOP = ShelfProvider.AUTHORITY + ".fromDesktop";
    private final ShelfActivity activity;
    private final ClipboardManager manager;
    private final Switch toggle;
    private final BroadcastReceiver screenOff = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            stop();
        }
    };
    private AlertDialog dialog;
    private ClipboardConnection connection;
    private long lastCopy;
    private boolean listening;

    ShelfClipboard(ShelfActivity activity) {
        this.activity = activity;
        manager = activity.getSystemService(ClipboardManager.class);
        toggle = activity.findViewById(R.id.sync_clipboard);
        toggle.setOnCheckedChangeListener((button, enabled) -> {
            if (!enabled) disconnect();
            else if (activity.unlocked() && activity.hasWindowFocus()) pair();
            else button.setChecked(false);
        });
    }

    private void pair() {
        View form = activity.getLayoutInflater().inflate(R.layout.clipboard_pair, null);
        EditText address = form.findViewById(R.id.clipboard_address);
        EditText code = form.findViewById(R.id.clipboard_code);
        dialog = K1.dialog(activity, R.string.sync_clipboard, R.drawable.clipboard)
                .setView(form).setNegativeButton(android.R.string.cancel, (d, which) -> stop())
                .setPositiveButton(R.string.clipboard_connect, null).setOnCancelListener(d -> stop()).create();
        dialog.getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        dialog.show();
        Button connect = dialog.getButton(AlertDialog.BUTTON_POSITIVE);
        connect.setActivated(true);
        connect.setFilterTouchesWhenObscured(true);
        connect.setOnClickListener(view -> {
            String host = Tailnet.address(address.getText());
            String pin = code.getText().toString();
            if (!Tailnet.validAddress(host)) {
                address.setError(activity.getString(R.string.clipboard_address));
                address.requestFocus();
            } else if (!pin.matches("[0-9]{8}")) {
                code.setError(activity.getString(R.string.clipboard_code));
                code.requestFocus();
            } else if (activity.unlocked()) {
                code.setText("");
                dialog.dismiss();
                dialog = null;
                toggle.setText(activity.getString(R.string.clipboard_connecting, host));
                activity.registerReceiver(screenOff, new IntentFilter(Intent.ACTION_SCREEN_OFF));
                connection = new ClipboardConnection(activity.getSystemService(ConnectivityManager.class), this, host);
                connection.start(pin);
            } else stop();
        });
        code.setOnEditorActionListener((view, action, event) ->
                action == EditorInfo.IME_ACTION_DONE && connect.performClick());
    }

    void ready(ClipboardConnection source) throws IOException {
        activity.onMain(() -> {
            if (source != connection || !source.isOpen() || !activity.unlocked()) throw new SecurityException();
            // Android also reports classification updates for older copies.
            lastCopy = System.currentTimeMillis();
            manager.addPrimaryClipChangedListener(this);
            listening = true;
            toggle.setText(activity.getString(R.string.clipboard_connected, source.address));
            return null;
        });
    }

    void receive(ClipboardConnection source, String text) throws IOException {
        activity.onMain(() -> {
            if (source != connection || !source.isOpen() || !listening || !activity.unlocked() || !activity.hasWindowFocus())
                throw new SecurityException();
            write(text);
            return null;
        });
    }

    void closed(ClipboardConnection source, int reason) {
        activity.runOnUiThread(() -> {
            if (source != connection) return;
            stop();
            if (activity.unlocked()) Toast.makeText(activity, reason, Toast.LENGTH_LONG).show();
        });
    }

    @Override public void onPrimaryClipChanged() {
        if (!listening || !activity.unlocked() || !activity.hasWindowFocus()) return;
        try {
            ClipData clip = manager.getPrimaryClip();
            if (clip == null || clip.getDescription().getTimestamp() <= lastCopy) return;
            lastCopy = clip.getDescription().getTimestamp();
            String text = plainText(clip);
            if (text != null && !connection.sendText(text)) closed(connection, R.string.clipboard_stopped);
        } catch (RuntimeException e) {
            closed(connection, R.string.clipboard_stopped);
        }
    }

    void stop() {
        toggle.setChecked(false);
    }

    private void disconnect() {
        toggle.setText(R.string.sync_clipboard);
        if (dialog != null) {
            dialog.dismiss();
            dialog = null;
        }
        if (connection != null) {
            connection.close();
            connection = null;
            activity.unregisterReceiver(screenOff);
        }
        if (listening) {
            listening = false;
            manager.removePrimaryClipChangedListener(this);
        }
    }

    static boolean valid(Object value) {
        if (!(value instanceof String text) || text.isEmpty() || text.length() > ShelfActivity.COPY_LIMIT
                || text.indexOf('\0') >= 0) return false;
        try {
            return UTF_8.newEncoder().encode(CharBuffer.wrap(text)).remaining() <= ShelfActivity.COPY_LIMIT;
        } catch (CharacterCodingException e) {
            return false;
        }
    }

    private static boolean fromDesktop(ClipDescription description) {
        PersistableBundle extras = description.getExtras();
        return extras != null && extras.getBoolean(FROM_DESKTOP);
    }

    private static String plainText(ClipData clip) {
        ClipDescription description = clip.getDescription();
        if (clip.getItemCount() != 1 || description.getMimeTypeCount() != 1
                || !description.hasMimeType(ClipDescription.MIMETYPE_TEXT_PLAIN)
                || description.isStyledText() || fromDesktop(description)) return null;
        PersistableBundle extras = description.getExtras();
        if (extras != null && extras.getBoolean(ClipDescription.EXTRA_IS_SENSITIVE)) return null;
        ClipData.Item item = clip.getItemAt(0);
        if (item.getText() == null || item.getHtmlText() != null
                || item.getUri() != null || item.getIntent() != null) return null;
        String text = item.getText().toString();
        return valid(text) ? text : null;
    }

    private void write(String text) throws IOException {
        ClipData clip = ClipData.newPlainText(activity.getString(R.string.shelf), text);
        PersistableBundle extras = new PersistableBundle();
        extras.putBoolean(FROM_DESKTOP, true);
        clip.getDescription().setExtras(extras);
        manager.setPrimaryClip(clip);
        ClipData result = manager.getPrimaryClip();
        if (result == null || !fromDesktop(result.getDescription()) || result.getItemCount() != 1
                || !text.equals(result.getItemAt(0).getText())) throw new IOException();
    }
}
