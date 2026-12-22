package io.github.alextjy.luna.nearby;

import android.net.ConnectivityManager;
import android.net.InetAddresses;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.os.Handler;
import android.os.Looper;
import android.util.JsonReader;
import android.util.JsonToken;

import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.StringReader;
import java.net.InetSocketAddress;
import java.net.Proxy;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.util.concurrent.ArrayBlockingQueue;

import static java.nio.charset.StandardCharsets.UTF_8;

/** A single outgoing connection, paired once and revoked by closing its socket. */
final class ClipboardConnection {
    private static final int PORT = 47652;
    private static final int TIMEOUT = 5000;
    private static final int MAX_LINE = 800 * 1024;
    private final ArrayBlockingQueue<String> outgoing = new ArrayBlockingQueue<>(8);
    private final Socket socket = new Socket(Proxy.NO_PROXY);
    private final ConnectivityManager connectivity;
    private final ShelfClipboard clipboard;
    final String address;

    ClipboardConnection(ConnectivityManager connectivity, ShelfClipboard clipboard, String address) {
        this.connectivity = connectivity;
        this.clipboard = clipboard;
        this.address = address;
    }

    static boolean validAddress(String address) {
        if (!address.startsWith("100.") || address.length() > 15) return false;
        String[] parts = address.split("\\.", -1);
        if (parts.length != 4) return false;
        for (String part : parts) {
            if (!part.matches("0|[1-9][0-9]{0,2}") || Integer.parseInt(part) > 255) return false;
        }
        int subnet = Integer.parseInt(parts[1]);
        int block = Integer.parseInt(parts[2]);
        // Tailscale reserves these ranges for services and ChromeOS.
        return subnet >= 64 && subnet <= 127 && !(subnet == 100 && (block == 0 || block == 100))
                && !(subnet == 115 && (block == 92 || block == 93));
    }

    private void connect(Network network) throws IOException {
        if (network == null) throw new SecurityException();
        NetworkCapabilities caps = connectivity.getNetworkCapabilities(network);
        if (caps == null || !caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN))
            throw new SecurityException();
        network.bindSocket(socket);
        socket.connect(new InetSocketAddress(InetAddresses.parseNumericAddress(address), PORT), TIMEOUT);
        String local = socket.getLocalAddress().getHostAddress();
        if (!validAddress(local) || address.equals(local)) throw new SecurityException();
    }

    void start(String code) {
        new Thread(() -> run(code), "Clipboard receive").start();
    }

    private void run(String code) {
        int error = R.string.clipboard_failed;
        try {
            Network network = connectivity.getActiveNetwork();
            ConnectivityManager.NetworkCallback watch = new ConnectivityManager.NetworkCallback() {
                @Override public void onAvailable(Network current) {
                    if (!current.equals(network)) close();
                }
                @Override public void onLost(Network lost) {
                    if (lost.equals(network)) close();
                }
            };
            connectivity.registerDefaultNetworkCallback(watch);
            try {
                connect(network);
                socket.setKeepAlive(true);
                socket.setTcpNoDelay(true);
                InputStream input = new BufferedInputStream(socket.getInputStream());
                OutputStream output = socket.getOutputStream();
                // Bound the entire handshake, including a peer sending a partial line.
                Handler main = new Handler(Looper.getMainLooper());
                Runnable timeout = this::close;
                main.postDelayed(timeout, TIMEOUT);
                try {
                    send(output, "code", code);
                    receive(input, true);
                } finally {
                    main.removeCallbacks(timeout);
                }
                clipboard.ready(this);
                error = R.string.clipboard_stopped;
                new Thread(() -> writeLoop(output), "Clipboard send").start();
                while (!socket.isClosed()) clipboard.receive(this, receive(input, false));
            } finally {
                connectivity.unregisterNetworkCallback(watch);
            }
        } catch (SecurityException denied) {
            error = R.string.clipboard_network;
        } catch (IOException | RuntimeException ignored) {
            // Protocol and transport errors end the grant. Never log frames or codes.
        } finally {
            close();
            clipboard.closed(this, error);
        }
    }

    boolean isOpen() {
        return !socket.isClosed();
    }

    boolean sendText(String text) {
        return isOpen() && outgoing.offer(text);
    }

    void close() {
        try {
            socket.close();
        } catch (IOException ignored) {}
        outgoing.clear();
        outgoing.offer("");
    }

    private void writeLoop(OutputStream output) {
        try {
            while (!socket.isClosed()) {
                String text = outgoing.take();
                if (text.isEmpty()) return;
                send(output, "text", text);
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        } catch (IOException ignored) {
            // Closing the socket wakes the reader, which reports disconnection.
        } finally {
            close();
        }
    }

    private static void send(OutputStream output, String key, String value) throws IOException {
        output.write(("{\"" + key + "\":" + JSONObject.quote(value) + "}\n").getBytes(UTF_8));
        output.flush();
    }

    static String line(InputStream input) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        for (int next = input.read(); next != '\n'; next = input.read()) {
            if (next < 0 || bytes.size() >= MAX_LINE) throw new IOException();
            bytes.write(next);
        }
        return UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes.toByteArray())).toString();
    }

    private static String receive(InputStream input, boolean pairing) throws IOException {
        try (JsonReader json = new JsonReader(new StringReader(line(input)))) {
            json.beginObject();
            String key = json.nextName();
            String text = null;
            if (pairing) {
                if (!"ready".equals(key) || !json.nextBoolean()) throw new IOException();
            } else {
                if (!"text".equals(key) || json.peek() != JsonToken.STRING) throw new IOException();
                text = json.nextString();
                if (!ShelfClipboard.valid(text)) throw new IOException();
            }
            json.endObject();
            if (json.peek() != JsonToken.END_DOCUMENT) throw new IOException();
            return text;
        }
    }
}
