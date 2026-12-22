package io.github.alextjy.luna.nearby;

import java.util.function.Function;
import java.util.function.LongConsumer;

// Alternate a prompt direct connection with a lower-power background wait.
// Android may return a GATT client without ever invoking its first callback.
final class ConnectionAttempts {
    private boolean background;

    void reset() {
        background = false;
    }

    <T> T start(Function<Boolean, T> connect, LongConsumer armTimeout) {
        boolean autoConnect = background;
        background = !background;
        T client = connect.apply(autoConnect);
        if (client != null) armTimeout.accept(autoConnect ? 45000 : 12000);
        return client;
    }
}
