package io.github.alextjy.luna.nearby;

import android.app.KeyguardManager;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.Binder;
import android.os.ParcelFileDescriptor;
import android.os.PowerManager;
import android.provider.OpenableColumns;
import android.webkit.MimeTypeMap;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.OutputStream;
import java.util.List;
import java.util.Locale;

import io.github.alextjy.luna.nearby.ShelfStore.Item;
import io.github.alextjy.luna.nearby.ShelfStore.Kind;

import static java.nio.charset.StandardCharsets.UTF_8;

/** Read-only Android shares and one-shot requests from an authorized adb shell. */
public final class ShelfProvider extends ContentProvider {
    static final String AUTHORITY = "io.github.alextjy.luna.nearby.shelf";
    private static final int SHELL_UID = 2000;
    private static ShelfStore store;

    @Override public boolean onCreate() {
        store = new ShelfStore(new File(getContext().getFilesDir(), "Shelf"));
        return true;
    }

    static ShelfStore store() { return store; }

    static Uri shareUri(Item item) {
        return new Uri.Builder().scheme("content").authority(AUTHORITY).appendPath("share")
                .appendPath(item.kind.name()).appendPath(item.name).appendPath(item.version).build();
    }

    static String mime(String name) {
        String ext = name.substring(name.lastIndexOf('.') + 1).toLowerCase(Locale.ROOT);
        if (ext.equals("md")) return "text/markdown";
        String type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext);
        return type == null ? "application/octet-stream" : type;
    }

    private Item shared(Uri uri) throws IOException {
        List<String> path = uri.getPathSegments();
        if (path.size() != 4 || !"share".equals(path.get(0))) throw new FileNotFoundException();
        return store.current(Kind.valueOf(path.get(1)), path.get(2), path.get(3));
    }

    @Override public String getType(Uri uri) {
        List<String> path = uri.getPathSegments();
        return path.size() == 4 && "share".equals(path.get(0)) ? mime(path.get(2)) : null;
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection, String[] args, String order) {
        String[] columns = projection == null
                ? new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE} : projection;
        MatrixCursor cursor = new MatrixCursor(columns);
        try {
            Item item = shared(uri);
            MatrixCursor.RowBuilder row = cursor.newRow();
            for (String column : columns) {
                if (OpenableColumns.DISPLAY_NAME.equals(column)) row.add(item.name);
                else if (OpenableColumns.SIZE.equals(column)) row.add(item.size);
                else row.add(null);
            }
        } catch (IOException | IllegalArgumentException ignored) {
            // A stale share has no rows.
        }
        return cursor;
    }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        List<String> path = uri.getPathSegments();
        if (path.size() == 2 && "control".equals(path.get(0))) {
            if (Binder.getCallingUid() != SHELL_UID || !path.get(1).matches("[0-9a-f]{32}"))
                throw new SecurityException();
            return control(uri, mode, path.get(1));
        }
        if (!"r".equals(mode)) throw new FileNotFoundException();
        try {
            synchronized (store) {
                return ParcelFileDescriptor.open(store.file(shared(uri)), ParcelFileDescriptor.MODE_READ_ONLY);
            }
        } catch (IOException | IllegalArgumentException error) {
            throw new FileNotFoundException();
        }
    }

    private boolean unlocked() {
        Context context = getContext();
        return ShelfActivity.foreground != null && context.getSystemService(PowerManager.class).isInteractive()
                && !context.getSystemService(KeyguardManager.class).isKeyguardLocked();
    }

    private ParcelFileDescriptor control(Uri uri, String mode, String nonce) throws FileNotFoundException {
        File cache = getContext().getCacheDir();
        File request = new File(cache, "shelf-" + nonce);
        if ("w".equals(mode)) {
            if (!unlocked()) throw new SecurityException();
            File[] old = cache.listFiles((dir, name) -> name.startsWith("shelf-"));
            if (old != null) for (File file : old)
                if (file.lastModified() < System.currentTimeMillis() - 300000) file.delete();
            try {
                if (!request.createNewFile()) throw new SecurityException();
                return ParcelFileDescriptor.open(request, ParcelFileDescriptor.MODE_WRITE_ONLY);
            } catch (IOException error) {
                throw new FileNotFoundException();
            }
        }
        if (!"r".equals(mode)) throw new FileNotFoundException();
        return openPipeHelper(uri, "application/octet-stream", null, request, (pipe, target, type, options, file) -> {
            try (OutputStream out = new ParcelFileDescriptor.AutoCloseOutputStream(pipe)) {
                reply(file, out);
            } catch (IOException ignored) {
                // The client closed the pipe.
            }
        });
    }

    private void reply(File file, OutputStream out) throws IOException {
        String error;
        try (DataInputStream in = new DataInputStream(new FileInputStream(file))) {
            long length = file.length();
            if (!file.delete() || !unlocked()) throw new SecurityException();
            int size = in.readInt();
            if (size <= 0 || size > 4 * 1024 * 1024) throw new IllegalArgumentException();
            byte[] header = new byte[size];
            in.readFully(header);
            JSONObject request = new JSONObject(new String(header, UTF_8));
            if (request.getLong("size") != length - size - Integer.BYTES) throw new IOException();
            String action = request.getString("action");
            JSONObject args = request.getJSONObject("arguments");
            if ("export".equals(action)) {
                FileInputStream data;
                Item item;
                synchronized (store) {
                    item = target(args);
                    data = new FileInputStream(store.file(item));
                }
                try (FileInputStream stream = data) {
                    send(out, json(item));
                    ShelfStore.copy(stream, out, Long.MAX_VALUE);
                }
                return;
            }
            JSONObject result = perform(action, args, in);
            if (!"list".equals(action) && !"read".equals(action)) {
                ShelfActivity activity = ShelfActivity.foreground;
                if (activity != null) activity.runOnUiThread(activity::refresh);
            }
            send(out, result);
            return;
        } catch (ShelfStore.Conflict e) {
            error = "conflict";
        } catch (IllegalArgumentException | JSONException e) {
            error = "invalid";
        } catch (SecurityException e) {
            error = "permission";
        } catch (IOException | RuntimeException e) {
            error = "failed";
        }
        out.write(("{\"error\":\"" + error + "\"}\n").getBytes(UTF_8));
    }

    private static void send(OutputStream out, JSONObject response) throws IOException {
        out.write((response + "\n").getBytes(UTF_8));
    }

    private static JSONObject json(Item item) throws JSONException {
        return new JSONObject().put("kind", item.kind.name()).put("name", item.name)
                .put("version", item.version).put("modified", item.modified).put("size", item.size)
                .put("title", item.title).put("preview", item.preview);
    }

    private static Item target(JSONObject args) throws IOException, JSONException {
        return store.current(Kind.valueOf(args.getString("kind")), args.getString("name"), args.getString("version"));
    }

    private JSONObject perform(String action, JSONObject args, DataInputStream in) throws IOException, JSONException {
        Kind kind = Kind.valueOf(args.getString("kind"));
        switch (action) {
            case "list":
                JSONArray items = new JSONArray();
                for (Item item : store.list(kind, args.optString("search"))) items.put(json(item));
                return new JSONObject().put("items", items);
            case "read":
                Item item = target(args);
                ShelfStore.Document doc = store.read(item);
                return json(item).put("title", doc.title).put("body", doc.body);
            case "save":
                Item old = args.has("name") || args.has("version") ? target(args) : null;
                return json(store.save(kind, old, args.optString("title"), args.getString("body")));
            case "import":
                return json(store.load(kind, args.getString("filename"), in));
            case "favorite":
                return json(store.favorite(target(args), args.getBoolean("enabled")));
            case "delete":
                if (!args.getBoolean("confirm")) throw new SecurityException();
                store.delete(target(args));
                return new JSONObject().put("deleted", true);
            case "copy":
            case "share":
                ShelfActivity activity = ShelfActivity.foreground;
                if (activity == null) throw new SecurityException();
                activity.deliver(target(args), action.equals("copy"));
                return new JSONObject().put("started", true);
            default:
                throw new IllegalArgumentException();
        }
    }

    @Override public Uri insert(Uri uri, ContentValues data) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues data, String selection, String[] args) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri uri, String selection, String[] args) { throw new UnsupportedOperationException(); }
}
