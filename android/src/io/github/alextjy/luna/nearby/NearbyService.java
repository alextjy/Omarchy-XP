package io.github.alextjy.luna.nearby;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.app.TaskStackBuilder;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.BluetoothStatusCodes;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;

import java.security.GeneralSecurityException;
import java.security.KeyPair;
import java.security.KeyPairGenerator;
import java.security.KeyStore;
import java.security.ProviderException;
import java.security.spec.ECGenParameterSpec;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.BooleanSupplier;

public final class NearbyService extends Service {
    private static final String CHANNEL = "nearby";
    private static final String KEY = "nearby";
    // The UI and GATT callbacks run on the same looper. No address or key
    // material is exposed through an exported receiver or a notification.
    static Runnable listener;
    static int status = R.string.stopped;
    static boolean running;
    static String address = "";
    static String code = "";

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final ExecutorService crypto = Executors.newSingleThreadExecutor();
    private final Runnable reconnect = this::connect;
    private final ConnectionAttempts attempts = new ConnectionAttempts();
    private final Runnable timeout = () -> retry(GattFailure.timeout(status));
    private BluetoothGatt link;
    private BluetoothGattCharacteristic proof;
    private byte[] challenge;
    private boolean writing;
    private KeyPair key;

    // A pending autoConnect can lose its GATT registration when Bluetooth
    // powers down before the first connection callback.
    private final BroadcastReceiver bluetooth = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (!running || key == null || !BluetoothAdapter.ACTION_STATE_CHANGED.equals(intent.getAction())) return;
            int state = intent.getIntExtra(BluetoothAdapter.EXTRA_STATE, BluetoothAdapter.ERROR);
            if (state == BluetoothAdapter.STATE_TURNING_OFF || state == BluetoothAdapter.STATE_OFF) {
                closeLink();
                show(R.string.bluetooth_off);
            } else if (state == BluetoothAdapter.STATE_ON && link == null) {
                handler.removeCallbacks(reconnect);
                attempts.reset();
                connect();
            }
        }
    };

    @Override public void onCreate() {
        super.onCreate();
        registerReceiver(bluetooth, new IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED));
    }

    @Override public IBinder onBind(Intent intent) { return null; }

    private static synchronized KeyPair loadKey() throws GeneralSecurityException, IOException {
        KeyStore store = KeyStore.getInstance("AndroidKeyStore");
        store.load(null);
        if (store.containsAlias(KEY)) {
            var entry = store.getEntry(KEY, null);
            if (!(entry instanceof KeyStore.PrivateKeyEntry signingKey))
                throw new GeneralSecurityException("Missing signing key");
            return new KeyPair(signingKey.getCertificate().getPublicKey(), signingKey.getPrivateKey());
        }
        KeyPairGenerator generator = KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_EC, "AndroidKeyStore");
        generator.initialize(new KeyGenParameterSpec.Builder(KEY, KeyProperties.PURPOSE_SIGN)
                .setAlgorithmParameterSpec(new ECGenParameterSpec("secp256r1"))
                .setDigests(KeyProperties.DIGEST_SHA256).build());
        return generator.generateKeyPair();
    }

    private Notification notification() {
        PendingIntent open = TaskStackBuilder.create(this)
                .addNextIntentWithParentStack(new Intent(this, NearbyActivity.class))
                .getPendingIntent(0, PendingIntent.FLAG_IMMUTABLE);
        PendingIntent stop = PendingIntent.getService(this, 1,
                new Intent(this, NearbyService.class).setAction("stop"), PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(this, CHANNEL).setSmallIcon(R.drawable.notification)
                .setContentTitle(getString(R.string.nearby)).setContentText(getString(status))
                .setOnlyAlertOnce(true).setOngoing(true).setContentIntent(open)
                .addAction(new Notification.Action.Builder(null, getString(R.string.stop), stop).build()).build();
    }

    private void show(int message) {
        if (status == message) return;
        status = message;
        getSystemService(NotificationManager.class).notify(1, notification());
        if (listener != null) listener.run();
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent == null || "stop".equals(intent.getAction())) {
            stopSelf();
            return START_NOT_STICKY;
        }
        if (running) return START_REDELIVER_INTENT;
        address = intent.getStringExtra("device");
        if (!BluetoothAdapter.checkBluetoothAddress(address)) {
            stopSelf();
            return START_NOT_STICKY;
        }
        try {
            getSystemService(NotificationManager.class).createNotificationChannel(
                    new NotificationChannel(CHANNEL, getString(R.string.nearby), NotificationManager.IMPORTANCE_LOW));
            status = R.string.connecting;
            startForeground(1, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
            running = true;
            if (listener != null) listener.run();
            crypto.execute(this::prepareKey);
        } catch (IllegalStateException error) {
            fail(R.string.stopped);
        } catch (SecurityException error) {
            fail(R.string.need_permission);
        }
        return START_REDELIVER_INTENT;
    }

    private void prepareKey() {
        try {
            KeyPair pair = loadKey();
            String fingerprint = Proof.fingerprint(pair);
            handler.post(() -> {
                if (crypto.isShutdown()) return;
                key = pair;
                code = fingerprint;
                if (listener != null) listener.run();
                connect();
            });
        } catch (GeneralSecurityException | IOException | ProviderException error) {
            handler.post(() -> {
                if (!crypto.isShutdown()) fail(R.string.key_error);
            });
        }
    }

    private void fail(int message) {
        status = message;
        closeLink();
        stopSelf();
    }

    private void closeLink() {
        handler.removeCallbacksAndMessages(null);
        BluetoothGatt old = link;
        link = null;
        proof = null;
        challenge = null;
        writing = false;
        if (old != null) {
            try { old.close(); } catch (SecurityException ignored) { }
        }
    }

    @Override public void onDestroy() {
        unregisterReceiver(bluetooth);
        crypto.shutdownNow();
        closeLink();
        running = false;
        code = "";
        if (status != R.string.key_error && status != R.string.need_permission) status = R.string.stopped;
        stopForeground(STOP_FOREGROUND_REMOVE);
        if (listener != null) listener.run();
        super.onDestroy();
    }

    private void retry(int message) {
        closeLink();
        show(message);
        handler.postDelayed(reconnect, 5000);
    }

    private void connect() {
        try {
            BluetoothAdapter adapter = getSystemService(BluetoothManager.class).getAdapter();
            if (adapter == null || !adapter.isEnabled()) {
                retry(R.string.bluetooth_off);
                return;
            }
            BluetoothDevice device = adapter.getRemoteDevice(address);
            if (device.getBondState() != BluetoothDevice.BOND_BONDED) {
                stopSelf();
                return;
            }
            show(R.string.connecting);
            link = attempts.start(autoConnect -> device.connectGatt(this, autoConnect, callbacks,
                    BluetoothDevice.TRANSPORT_LE, BluetoothDevice.PHY_LE_1M_MASK, handler),
                    delay -> handler.postDelayed(timeout, delay));
            if (link == null) retry(R.string.retry);
        } catch (IllegalStateException error) {
            retry(R.string.retry);
        } catch (SecurityException error) {
            fail(R.string.need_permission);
        }
    }

    // Bluetooth may be disabled or its permission revoked between callbacks.
    private void perform(BooleanSupplier operation) {
        try {
            if (!operation.getAsBoolean()) retry(R.string.retry);
        } catch (IllegalStateException error) {
            retry(R.string.retry);
        } catch (SecurityException error) {
            fail(R.string.need_permission);
        }
    }

    private void expectReply() {
        handler.removeCallbacks(timeout);
        handler.postDelayed(timeout, 12000);
    }

    private final BluetoothGattCallback callbacks = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt gatt, int result, int state) {
            if (gatt != link) return;
            if (result != BluetoothGatt.GATT_SUCCESS || state != BluetoothProfile.STATE_CONNECTED) {
                retry(R.string.retry);
                return;
            }
            show(R.string.negotiating);
            expectReply();
            perform(() -> gatt.requestMtu(247));
        }

        @Override public void onMtuChanged(BluetoothGatt gatt, int mtu, int result) {
            if (gatt != link || proof != null) return;
            if (result != BluetoothGatt.GATT_SUCCESS || mtu < Proof.MIN_MTU) {
                retry(R.string.mtu_failed);
                return;
            }
            show(R.string.discovering);
            expectReply();
            perform(gatt::discoverServices);
        }

        @Override public void onServicesDiscovered(BluetoothGatt gatt, int result) {
            if (gatt != link) return;
            var service = gatt.getService(Proof.SERVICE);
            proof = service == null ? null : service.getCharacteristic(Proof.CHARACTERISTIC);
            var descriptor = proof == null ? null : proof.getDescriptor(Proof.CCC);
            if (result != BluetoothGatt.GATT_SUCCESS || descriptor == null) {
                retry(R.string.service_missing);
                return;
            }
            show(R.string.subscribing);
            expectReply();
            perform(() -> gatt.setCharacteristicNotification(proof, true) && subscribe(gatt, descriptor));
        }

        @Override public void onDescriptorWrite(BluetoothGatt gatt, BluetoothGattDescriptor descriptor, int result) {
            if (gatt != link) return;
            if (result == BluetoothGatt.GATT_SUCCESS) {
                show(R.string.waiting_challenge);
                expectReply();
            } else retry(GattFailure.write(result, R.string.subscription_failed));
        }

        @Override public void onServiceChanged(BluetoothGatt gatt) {
            if (gatt == link) retry(R.string.retry);
        }

        @Override public void onCharacteristicChanged(BluetoothGatt gatt, BluetoothGattCharacteristic ch, byte[] value) {
            if (gatt != link || ch != proof || challenge != null || writing || value == null || value.length != 16) return;
            challenge = value.clone();
            perform(gatt::readRemoteRssi);
        }

        @SuppressWarnings("deprecation")
        @Override public void onCharacteristicChanged(BluetoothGatt gatt, BluetoothGattCharacteristic ch) {
            onCharacteristicChanged(gatt, ch, ch.getValue());
        }

        @Override public void onReadRemoteRssi(BluetoothGatt gatt, int rssi, int result) {
            if (gatt != link || challenge == null) return;
            byte[] nonce = challenge;
            challenge = null;
            if (result != BluetoothGatt.GATT_SUCCESS || rssi < -126 || rssi >= 0) return;
            writing = true;
            crypto.execute(() -> signReading(gatt, nonce, rssi));
        }

        @Override public void onCharacteristicWrite(BluetoothGatt gatt, BluetoothGattCharacteristic ch, int result) {
            if (gatt != link || ch != proof) return;
            writing = false;
            if (attempts.proofWritten(result)) {
                expectReply();
                show(R.string.connected);
            } else retry(GattFailure.write(result, R.string.retry));
        }
    };

    private void signReading(BluetoothGatt gatt, byte[] nonce, int rssi) {
        try {
            byte[] packet = Proof.sign(key, nonce, rssi);
            handler.post(() -> {
                if (gatt == link) perform(() -> write(gatt, packet));
            });
        } catch (GeneralSecurityException | ProviderException error) {
            handler.post(() -> {
                if (gatt == link) fail(R.string.key_error);
            });
        }
    }

    @SuppressWarnings("deprecation")
    private boolean subscribe(BluetoothGatt gatt, BluetoothGattDescriptor descriptor) {
        byte[] enable = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE;
        if (Build.VERSION.SDK_INT >= 33)
            return gatt.writeDescriptor(descriptor, enable) == BluetoothStatusCodes.SUCCESS;
        return descriptor.setValue(enable) && gatt.writeDescriptor(descriptor);
    }

    @SuppressWarnings("deprecation")
    private boolean write(BluetoothGatt gatt, byte[] packet) {
        if (Build.VERSION.SDK_INT >= 33)
            return gatt.writeCharacteristic(proof, packet, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)
                    == BluetoothStatusCodes.SUCCESS;
        proof.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        return proof.setValue(packet) && gatt.writeCharacteristic(proof);
    }
}
