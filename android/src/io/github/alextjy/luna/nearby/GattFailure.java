package io.github.alextjy.luna.nearby;

import android.bluetooth.BluetoothGatt;

final class GattFailure {
    static int timeout(int stage) {
        return stage == R.string.subscribing ? R.string.subscription_timeout : R.string.retry;
    }

    static int write(int result, int fallback) {
        return result == BluetoothGatt.GATT_INSUFFICIENT_AUTHENTICATION
                ? R.string.authentication_required : fallback;
    }
}
