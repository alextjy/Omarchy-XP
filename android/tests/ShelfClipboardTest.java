package io.github.alextjy.luna.nearby;

import java.io.ByteArrayInputStream;
import java.io.IOException;

import static java.nio.charset.StandardCharsets.UTF_8;

public final class ShelfClipboardTest {
    private static void check(boolean expected, Object value) {
        if (ShelfClipboard.valid(value) != expected) throw new AssertionError("Unexpected clipboard validation");
    }

    private static void rejectLine(byte[] bytes) {
        try {
            ClipboardConnection.line(new ByteArrayInputStream(bytes));
            throw new AssertionError("Invalid frame accepted");
        } catch (IOException expected) {}
    }

    public static void main(String[] args) throws IOException {
        check(false, null);
        check(false, 123);
        check(false, "");
        check(false, "before\0after");
        check(false, "\ud83d");
        check(false, "\ude00");
        check(true, "  \n剪貼簿 \r\n😃\t\"quoted\"  ");
        check(true, "a".repeat(131072));
        check(false, "a".repeat(131073));
        check(true, "😃".repeat(32768));
        check(false, "😃".repeat(32768) + "a");
        check(false, "文".repeat(43691));
        if (!Tailnet.address(" 100。90．1.2 ").equals("100.90.1.2"))
            throw new AssertionError("Full-width address punctuation");
        for (String address : new String[]{"100.64.0.1", "100.127.255.254", "100.76.54.32"}) {
            if (!Tailnet.validAddress(address)) throw new AssertionError(address);
        }
        for (String address : new String[]{"127.0.0.1", "100.63.255.255", "100.128.0.1", "100.80.00.1",
                "100.65.10.256", "100.65.1", "100.65.1.", "100.77.88.1:22", "100.100.100.100",
                "100.115.93.11", "100.100.0.9", "192.168.1.1", "example.com", "100.71.2.3\n"}) {
            if (Tailnet.validAddress(address)) throw new AssertionError(address);
        }
        String max = "😃".repeat(800 * 1024 / 4);
        ByteArrayInputStream input = new ByteArrayInputStream((max + "\nsecond\n").getBytes(UTF_8));
        if (!ClipboardConnection.line(input).equals(max) || !ClipboardConnection.line(input).equals("second"))
            throw new AssertionError("Failed to split UTF-8 lines");
        rejectLine((max + "x\n").getBytes(UTF_8));
        rejectLine("truncated".getBytes(UTF_8));
        rejectLine(new byte[]{(byte) 0xff, '\n'});
    }
}
