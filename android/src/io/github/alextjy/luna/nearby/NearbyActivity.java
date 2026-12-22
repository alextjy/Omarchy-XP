package io.github.alextjy.luna.nearby;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothManager;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.view.View;
import android.view.WindowInsets;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.Spinner;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;

public final class NearbyActivity extends Activity {
    private final List<BluetoothDevice> devices = new ArrayList<>();
    private Spinner chooser;
    private TextView status;
    private Button toggle;
    private String selected = "";
    private final BroadcastReceiver bluetooth = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            render();
        }
    };

    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().setDecorFitsSystemWindows(false);
        setContentView(R.layout.nearby);
        findViewById(R.id.root).setOnApplyWindowInsetsListener((view, window) -> {
            Insets bars = window.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom);
            return window;
        });
        chooser = findViewById(R.id.devices);
        status = findViewById(R.id.status);
        toggle = findViewById(R.id.toggle);
        findViewById(R.id.back).setOnClickListener(view -> finish());
        findViewById(R.id.settings).setOnClickListener(view ->
                startActivity(new Intent(Settings.ACTION_BLUETOOTH_SETTINGS)));
        findViewById(R.id.grant).setOnClickListener(view -> {
            String[] permissions = Build.VERSION.SDK_INT >= 33
                    ? new String[]{Manifest.permission.BLUETOOTH_CONNECT, Manifest.permission.POST_NOTIFICATIONS}
                    : new String[]{Manifest.permission.BLUETOOTH_CONNECT};
            requestPermissions(permissions, 1);
        });
        toggle.setOnClickListener(view -> {
            Intent intent = new Intent(this, NearbyService.class);
            if (NearbyService.running) {
                stopService(intent);
            } else {
                int position = chooser.getSelectedItemPosition();
                if (position < 0 || position >= devices.size() || !allowed()) {
                    render();
                    return;
                }
                try {
                    startForegroundService(intent.putExtra("device", devices.get(position).getAddress()));
                } catch (SecurityException error) {
                    render();
                }
            }
        });
    }

    private boolean allowed() {
        return checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED;
    }

    @Override protected void onResume() {
        super.onResume();
        IntentFilter filter = new IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED);
        filter.addAction(BluetoothDevice.ACTION_BOND_STATE_CHANGED);
        registerReceiver(bluetooth, filter);
        NearbyService.listener = this::render;
        render();
    }

    @Override protected void onPause() {
        unregisterReceiver(bluetooth);
        NearbyService.listener = null;
        super.onPause();
    }

    private void render() {
        int current = chooser.getSelectedItemPosition();
        if (NearbyService.running) selected = NearbyService.address;
        else if (current >= 0 && current < devices.size()) selected = devices.get(current).getAddress();
        devices.clear();
        List<String> names = new ArrayList<>();
        BluetoothManager manager = getSystemService(BluetoothManager.class);
        BluetoothAdapter adapter = manager == null ? null : manager.getAdapter();
        boolean running = NearbyService.running;
        int message = NearbyService.status;
        try {
            if (adapter == null) message = R.string.bluetooth_missing;
            else if (!allowed()) message = R.string.need_permission;
            else if (!adapter.isEnabled()) message = R.string.bluetooth_off;
            else {
                for (BluetoothDevice device : adapter.getBondedDevices()) {
                    devices.add(device);
                    String name = device.getName();
                    names.add((name == null ? "" : name + " · ") + device.getAddress());
                }
                if (devices.isEmpty()) message = R.string.unpaired;
            }
        } catch (SecurityException error) {
            devices.clear();
            names.clear();
            message = R.string.need_permission;
        }
        ArrayAdapter<String> list = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, names);
        list.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        chooser.setAdapter(list);
        for (int i = 0; i < devices.size(); ++i)
            if (devices.get(i).getAddress().equals(selected)) chooser.setSelection(i);
        status.setText(message);
        chooser.setEnabled(!running);
        chooser.setVisibility(names.isEmpty() ? View.GONE : View.VISIBLE);
        findViewById(R.id.label).setVisibility(chooser.getVisibility());
        findViewById(R.id.grant).setVisibility(adapter == null || allowed() ? View.GONE : View.VISIBLE);
        findViewById(R.id.settings).setVisibility(adapter == null ? View.GONE : View.VISIBLE);
        toggle.setText(running ? R.string.stop : R.string.start);
        toggle.setVisibility(running || !names.isEmpty() ? View.VISIBLE : View.GONE);
        TextView code = findViewById(R.id.code);
        code.setText(NearbyService.code);
        code.setVisibility(running && !NearbyService.code.isEmpty() ? View.VISIBLE : View.GONE);
        findViewById(R.id.compare).setVisibility(code.getVisibility());
    }
}
