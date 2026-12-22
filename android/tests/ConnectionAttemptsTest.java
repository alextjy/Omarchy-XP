package io.github.alextjy.luna.nearby;

import java.util.ArrayList;
import java.util.List;
import java.util.function.Function;

public final class ConnectionAttemptsTest {
    public static void main(String[] args) {
        ConnectionAttempts attempts = new ConnectionAttempts();
        List<Boolean> modes = new ArrayList<>();
        List<Long> deadlines = new ArrayList<>();
        Object client = new Object();
        Function<Boolean, Object> silentDevice = background -> {
            modes.add(background);
            return client; // No connection callback follows.
        };

        for (int i = 0; i < 3; i++) {
            if (attempts.start(silentDevice, deadlines::add) != client)
                throw new AssertionError("Lost GATT handle");
        }
        if (attempts.proofWritten(0x05))
            throw new AssertionError("Authentication failure accepted");
        attempts.start(silentDevice, deadlines::add);
        attempts.start(silentDevice, deadlines::add);
        if (!attempts.proofWritten(0))
            throw new AssertionError("Signed write rejected");
        attempts.start(silentDevice, deadlines::add);
        if (!modes.equals(List.of(false, true, false, true, false, false)))
            throw new AssertionError("Unexpected autoConnect modes " + modes);
        if (!deadlines.equals(List.of(12000L, 45000L, 12000L, 45000L, 12000L, 12000L)))
            throw new AssertionError("Missing first-callback timeout " + deadlines);

        if (attempts.start(background -> null, deadlines::add) != null || deadlines.size() != 6)
            throw new AssertionError("A failed initiation must only use the service retry timer");
    }
}
