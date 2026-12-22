package io.github.alextjy.luna.nearby;

public final class GattFailureTest {
    public static void main(String[] args) {
        for (int fallback : new int[]{R.string.subscription_failed, R.string.retry}) {
            if (GattFailure.write(0x05, fallback) != R.string.authentication_required)
                throw new AssertionError("ATT authentication failure lost");
            if (GattFailure.write(0x85, fallback) != fallback)
                throw new AssertionError("Generic error mistaken for a pairing problem");
        }
        if (GattFailure.timeout(R.string.subscribing) != R.string.subscription_timeout)
            throw new AssertionError("Missing descriptor callback should identify subscription timeout");
        if (GattFailure.timeout(R.string.waiting_challenge) != R.string.retry)
            throw new AssertionError("An established subscription must not report a descriptor timeout");
    }
}
