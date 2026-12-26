package io.github.alextjy.luna.nearby;

import design.k1.K1Tokens;
import design.k1.K1Views;

import android.app.Activity;
import android.app.KeyguardManager;
import android.graphics.Bitmap;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.widget.AbsListView;
import android.widget.BaseAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.TextView;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.HashMap;
import java.util.Map;

public final class RemoteActivity extends Activity implements RemoteClient.Listener {
    private enum Tab { WINDOWS, APPS, DESKTOP }

    private final Map<String, Bitmap> icons = new HashMap<>();
    private final Entries windows = new Entries(false);
    private final Entries apps = new Entries(true);
    private EditText address, pin, input;
    private TextView status, title, empty;
    private Button connect, exit;
    private RemoteScreen screen;
    private RemoteClient client;
    private Tab selected = Tab.WINDOWS;
    private String host = "";
    private String token = "";
    private int frame, viewRevision;
    private boolean connected, keyboard, screenReady;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        K1.page(this, R.layout.remote);
        address = findViewById(R.id.remote_ip);
        pin = findViewById(R.id.remote_pin);
        input = findViewById(R.id.remote_input);
        status = findViewById(R.id.remote_status);
        title = findViewById(R.id.remote_title);
        empty = findViewById(R.id.remote_empty);
        screen = findViewById(R.id.remote_display);
        connect = findViewById(R.id.remote_connect);
        exit = findViewById(R.id.remote_exit);
        connect.setActivated(true);
        findViewById(R.id.remote_send).setActivated(true);
        address.setText(getPreferences(MODE_PRIVATE).getString("address", ""));
        exit.setOnClickListener(v -> {
            if (connected) {
                disconnect(true);
                reset(0);
            } else finishAfterTransition();
        });
        connect.setOnClickListener(v -> connect());
        pin.setOnEditorActionListener((v, action, event) -> {
            connect();
            return true;
        });
        setupList(R.id.remote_list, windows);
        setupList(R.id.remote_grid, apps);
        findViewById(R.id.remote_windows).setOnClickListener(v -> select(Tab.WINDOWS));
        findViewById(R.id.remote_apps).setOnClickListener(v -> select(Tab.APPS));
        findViewById(R.id.remote_desktop).setOnClickListener(v -> select(Tab.DESKTOP));
        findViewById(R.id.remote_keyboard).setOnClickListener(v -> keyboard(!keyboard));
        findViewById(R.id.remote_send).setOnClickListener(v -> send());
        input.setOnEditorActionListener((v, action, event) -> {
            send();
            return true;
        });
        key(R.id.remote_backspace, "BackSpace");
        key(R.id.remote_enter, "Return");
        key(R.id.remote_esc, "Escape");
        key(R.id.remote_tab, "Tab");
    }

    private void setupList(int id, Entries adapter) {
        AbsListView list = findViewById(id);
        list.setAdapter(adapter);
        list.setOnItemClickListener((parent, row, position, itemId) -> {
            // Use the identity actually drawn on this row, even if the desktop
            // pushes a reordered list between touch-down and release.
            if (connected && row.getTag() instanceof String target)
                client.send(adapter.drawer ? "launch" : "focus", "id", target);
        });
    }

    private void key(int id, String key) {
        findViewById(id).setOnClickListener(v -> {
            if (connected && screenReady) client.send("type", "frame", frame, "key", key);
        });
    }

    private void send() {
        if (!connected || !screenReady || input.length() == 0) return;
        client.send("type", "frame", frame, "text", input.getText().toString());
        input.setText("");
    }

    private void keyboard(boolean show) {
        keyboard = show;
        visible(R.id.remote_keys, show);
        visible(R.id.remote_special, show);
        InputMethodManager ime = getSystemService(InputMethodManager.class);
        if (show) {
            input.requestFocus();
            ime.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
        } else ime.hideSoftInputFromWindow(input.getWindowToken(), 0);
    }

    private void connect() {
        if (client != null || getSystemService(KeyguardManager.class).isDeviceLocked()) return;
        String ip = Tailnet.address(address.getText());
        String code = pin.getText().toString();
        if (!host.equals(ip) || !code.isEmpty()) token = "";
        if (!Tailnet.validAddress(ip) || (token.isEmpty() && !code.matches("[0-9]{8}"))) {
            status.setTextColor(K1Tokens.danger);
            status.setText(R.string.remote_invalid);
            status.post(() -> status.requestRectangleOnScreen(new android.graphics.Rect(0, 0,
                    status.getWidth(), status.getHeight())));
            return;
        }
        keyboard(false);
        host = ip;
        address.setText(ip);
        pin.setText("");
        address.setEnabled(false);
        pin.setEnabled(false);
        connect.setEnabled(false);
        status.setTextColor(K1Tokens.muted);
        status.setText(R.string.connecting);
        client = new RemoteClient(this, this);
        client.connect(ip, token.isEmpty() ? code : token);
    }

    private void disconnect(boolean revoke) {
        if (client != null) {
            if (connected && revoke) {
                client.send("close");
                token = "";
            } else client.close();
        }
        client = null;
    }

    @Override protected void onPause() {
        super.onPause();
        disconnect(isFinishing());
        reset(0);
    }

    @Override protected void onResume() {
        super.onResume();
        if (!token.isEmpty()) connect();
    }

    private void header() {
        title.setText(connected ? host : getString(R.string.remote));
        title.setTypeface(getResources().getFont(connected ? R.font.k1_mono : R.font.k1_sans),
                android.graphics.Typeface.BOLD);
        exit.setCompoundDrawablesRelativeWithIntrinsicBounds(connected ? 0 : R.drawable.back, 0, 0, 0);
        exit.setText(connected ? getString(R.string.remote_end) : "");
        exit.setContentDescription(getString(connected ? R.string.remote_end : R.string.back));
        exit.setTooltipText(exit.getContentDescription());
    }

    private void reset(int reason) {
        connected = false;
        selected = Tab.WINDOWS;
        viewRevision = 0;
        input.setText("");
        pin.setText("");
        address.setEnabled(true);
        pin.setEnabled(true);
        connect.setEnabled(true);
        connect.setText(token.isEmpty() ? R.string.remote_connect : R.string.remote_reconnect);
        status.setTextColor(K1Tokens.danger);
        status.setText(reason == 0 ? "" : getString(reason));
        header();
        visible(R.id.remote_setup, true);
        visible(R.id.remote_content, false);
        visible(R.id.remote_tabs, false);
        resetScreen(0);
        icons.clear();
        windows.update(new JSONArray());
        apps.update(new JSONArray());
    }

    @Override public void ended(RemoteClient source, int reason) {
        runOnUiThread(() -> {
            if (source != client) return;
            client = null;
            if (reason == R.string.remote_error) token = "";
            reset(reason);
        });
    }

    @Override public void message(RemoteClient source, JSONObject data, Map<String, Bitmap> received) throws JSONException {
        if (data.has("windows")) {
            JSONArray windowList = data.getJSONArray("windows");
            JSONArray appList = data.getJSONArray("apps");
            runOnUiThread(() -> {
                if (source != client) return;
                icons.putAll(received);
                windows.update(windowList);
                apps.update(appList);
                showEmpty();
            });
            return;
        }
        runOnUiThread(() -> {
            if (source != client) return;
            if (data.has("token")) {
                token = data.optString("token");
                getPreferences(MODE_PRIVATE).edit().putString("address", host).apply();
                connected = true;
                header();
                visible(R.id.remote_setup, false);
                visible(R.id.remote_content, true);
                visible(R.id.remote_tabs, true);
                select(Tab.WINDOWS);
            } else if (data.has("viewing")) {
                int revision = data.optInt("revision");
                if (revision != 0 && revision != viewRevision) return;
                resetScreen(data.optBoolean("viewing") ? data.optInt("frame") : 0);
                if (frame != 0) selected = Tab.DESKTOP;
                else if (selected == Tab.DESKTOP) selected = Tab.WINDOWS;
                drawTabs();
            } else if (data.has("error")) {
                if ("view".equals(data.optString("operation")) && selected == Tab.DESKTOP)
                    select(Tab.WINDOWS);
                toast(getString("capture".equals(data.optString("error"))
                        ? R.string.remote_capture : R.string.remote_unavailable));
            } else if (data.optString("requested").equals("launch")) {
                String name = apps.name(data.optString("id"));
                if (!name.isEmpty()) toast(getString(R.string.remote_launch, name));
            }
        });
    }

    @Override public void image(RemoteClient source, int generation, int width, int height, int x, int y, Bitmap patch) {
        runOnUiThread(() -> {
            if (client != source || frame != generation || selected != Tab.DESKTOP) return;
            screen.patch(width, height, x, y, patch);
            if (!screenReady) {
                screenReady = true;
                visible(R.id.remote_keyboard, true);
            }
            client.send("ack", "frame", generation);
        });
    }

    private void resetScreen(int generation) {
        frame = generation;
        screenReady = false;
        screen.reset(frame == 0 ? null : client, frame);
        visible(R.id.remote_keyboard, false);
        if (keyboard) keyboard(false);
    }

    private void select(Tab tab) {
        if (!connected) return;
        if ((selected == Tab.DESKTOP) != (tab == Tab.DESKTOP)) {
            resetScreen(0);
            client.send("view", "enabled", tab == Tab.DESKTOP, "revision", ++viewRevision);
            if (tab == Tab.DESKTOP) toast(getString(R.string.remote_gestures));
        }
        selected = tab;
        drawTabs();
    }

    private void drawTabs() {
        boolean desktop = selected == Tab.DESKTOP;
        visible(R.id.remote_display, desktop);
        visible(R.id.remote_grid, selected == Tab.APPS);
        visible(R.id.remote_list, selected == Tab.WINDOWS);
        highlight(R.id.remote_windows, selected == Tab.WINDOWS);
        highlight(R.id.remote_apps, selected == Tab.APPS);
        highlight(R.id.remote_desktop, desktop);
        showEmpty();
    }

    private void highlight(int id, boolean active) {
        Button button = findViewById(id);
        K1.select(button, active);
        if (active) K1Views.reveal(findViewById(R.id.remote_tabs), button);
    }

    private void showEmpty() {
        boolean drawer = selected == Tab.APPS;
        K1Views.emptyIcon(empty, drawer ? R.drawable.apps : R.drawable.app);
        empty.setText(drawer ? R.string.remote_no_apps : R.string.remote_no_windows);
        visible(R.id.remote_empty, selected != Tab.DESKTOP && (drawer ? apps : windows).isEmpty());
    }

    private void visible(int id, boolean show) {
        findViewById(id).setVisibility(show ? View.VISIBLE : View.GONE);
    }

    private void toast(String message) {
        Toast.makeText(this, message, Toast.LENGTH_SHORT).show();
    }

    private final class Entries extends BaseAdapter {
        final boolean drawer;
        private JSONArray rows = new JSONArray();

        Entries(boolean drawer) { this.drawer = drawer; }
        void update(JSONArray values) {
            rows = values;
            notifyDataSetChanged();
        }
        String name(String id) {
            for (int i = 0; i < getCount(); i++)
                if (id.equals(getItem(i).optString("id"))) return getItem(i).optString("name");
            return "";
        }
        @Override public int getCount() { return rows.length(); }
        @Override public JSONObject getItem(int index) { return rows.optJSONObject(index); }
        @Override public long getItemId(int index) { return index; }
        @Override public View getView(int index, View view, ViewGroup parent) {
            if (view == null) view = getLayoutInflater().inflate(
                    drawer ? R.layout.remote_app : R.layout.remote_window, parent, false);
            JSONObject row = getItem(index);
            if (row == null) return view;
            view.setTag(row.optString("id"));
            ImageView icon = view.findViewById(R.id.remote_icon);
            Bitmap image = icons.get(row.optString("icon"));
            if (image == null) icon.setImageResource(R.drawable.omarchy);
            else icon.setImageBitmap(image);
            TextView name = view.findViewById(R.id.remote_name);
            name.setText(row.optString("name"));
            if (drawer) return view;

            boolean active = row.optBoolean("active");
            view.setActivated(active);
            name.setTextColor(active ? K1Tokens.selectedText : K1Tokens.ink);
            view.setStateDescription(active ? getString(R.string.remote_current) : null);
            TextView detail = view.findViewById(R.id.remote_detail);
            String text = row.optString("title");
            if (row.optBoolean("minimized")) text = getString(R.string.remote_minimized) + " · " + text;
            detail.setText(text);
            detail.setVisibility(text.isEmpty() || text.contentEquals(name.getText()) ? View.GONE : View.VISIBLE);
            TextView workspace = view.findViewById(R.id.remote_space);
            int number = row.optInt("workspace");
            workspace.setText(number == 0 ? "·" : Integer.toString(number));
            workspace.setContentDescription(number == 0 ? null : getString(R.string.remote_workspace, number));
            return view;
        }
    }
}
