package io.github.alextjy.luna.nearby;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.ConnectivityManager;
import android.util.Base64;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.DataInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.net.Proxy;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;

final class RemoteClient {
    interface Listener {
        void message(RemoteClient source, JSONObject data, Map<String, Bitmap> icons) throws JSONException;
        void image(RemoteClient source, int frame, int width, int height, int x, int y, Bitmap patch);
        void ended(RemoteClient source, int reason);
    }

    private static final int PORT = 47931;
    private static final int MAX_PACKET = 4 * 1024 * 1024;
    private final Socket socket = new Socket(Proxy.NO_PROXY);
    private final ScheduledExecutorService writer = Executors.newSingleThreadScheduledExecutor();
    private final AtomicInteger queued = new AtomicInteger();
    private final Listener listener;
    private final ConnectivityManager connectivity;
    private OutputStream output;

    RemoteClient(Context context, Listener listener) {
        connectivity = context.getSystemService(ConnectivityManager.class);
        this.listener = listener;
    }

    void connect(String ip, String code) {
        new Thread(() -> receive(ip, code), "Luna remote").start();
    }

    private void receive(String ip, String code) {
        int reason = code.length() == 8 ? R.string.remote_error : R.string.remote_dropped;
        try (Tailnet connection = new Tailnet(connectivity, socket, ip, PORT)) {
            reason = R.string.remote_error;
            socket.setSoTimeout(8000);
            output = socket.getOutputStream();
            write(new JSONObject().put("version", 1).put("code", code).toString());
            DataInputStream input = new DataInputStream(new BufferedInputStream(socket.getInputStream()));
            JSONObject hello = readJson(input, input.readInt());
            if (hello.getInt("version") != 1 || !hello.getString("token").matches("[a-f0-9]{48}")) return;
            listener.message(this, hello, Map.of());
            reason = R.string.remote_dropped;
            socket.setSoTimeout(20000);
            writer.scheduleAtFixedRate(() -> write("{\"op\":\"ping\"}"), 6, 6, TimeUnit.SECONDS);
            while (!socket.isClosed()) {
                int length = input.readInt();
                if (length < 0) readImage(input, -length);
                else {
                    JSONObject data = readJson(input, length);
                    Map<String, Bitmap> icons = new HashMap<>();
                    JSONObject images = data.optJSONObject("icons");
                    if (images != null) {
                        for (var keys = images.keys(); keys.hasNext();) {
                            String key = keys.next();
                            icons.put(key, decode(Base64.decode(images.getString(key), Base64.DEFAULT), 128, 128));
                        }
                    }
                    if (!data.has("pong")) listener.message(this, data, icons);
                }
            }
        } catch (SecurityException denied) {
            reason = R.string.remote_offline;
        } catch (IOException | JSONException | RuntimeException ignored) {
            // The activity discards callbacks belonging to a cancelled connection.
        } finally {
            close();
            listener.ended(this, reason);
        }
    }

    private static byte[] read(DataInputStream input, int size) throws IOException {
        if (size <= 0 || size > MAX_PACKET) throw new IOException();
        byte[] bytes = new byte[size];
        input.readFully(bytes);
        return bytes;
    }

    private static JSONObject readJson(DataInputStream input, int length) throws IOException, JSONException {
        return new JSONObject(new String(read(input, length), StandardCharsets.UTF_8));
    }

    private static Bitmap decode(byte[] data, int width, int height) throws IOException {
        BitmapFactory.Options info = new BitmapFactory.Options();
        info.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(data, 0, data.length, info);
        if (info.outWidth <= 0 || info.outHeight <= 0 || info.outWidth > width || info.outHeight > height)
            throw new IOException();
        Bitmap bitmap = BitmapFactory.decodeByteArray(data, 0, data.length);
        if (bitmap == null) throw new IOException();
        return bitmap;
    }

    private void readImage(DataInputStream input, int length) throws IOException {
        if (length <= 12 || length > MAX_PACKET) throw new IOException();
        int frame = input.readInt();
        int width = input.readUnsignedShort();
        int height = input.readUnsignedShort();
        int x = input.readUnsignedShort();
        int y = input.readUnsignedShort();
        if (width > 1440 || height > 1440 || x >= width || y >= height) throw new IOException();
        Bitmap patch = decode(read(input, length - 12), width - x, height - y);
        listener.image(this, frame, width, height, x, y, patch);
    }

    private void write(String line) {
        try {
            output.write((line + "\n").getBytes(StandardCharsets.UTF_8));
        } catch (IOException failure) {
            close();
        }
    }

    void send(String operation, Object... fields) {
        if (socket.isClosed()) return;
        if (queued.incrementAndGet() > 64) {
            close();
            return;
        }
        try {
            JSONObject data = new JSONObject().put("op", operation);
            for (int index = 0; index < fields.length; index += 2)
                data.put((String) fields[index], fields[index + 1]);
            writer.execute(() -> {
                queued.decrementAndGet();
                write(data.toString());
                if (operation.equals("close")) close();
            });
        } catch (JSONException | RejectedExecutionException failure) {
            close();
        }
    }

    void close() {
        writer.shutdownNow();
        try {
            socket.close();
        } catch (IOException ignored) {}
    }
}
