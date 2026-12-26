package io.github.alextjy.luna.nearby;

import design.k1.K1Views;

import android.app.Activity;
import android.app.KeyguardManager;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.PowerManager;
import android.provider.OpenableColumns;
import android.text.Editable;
import android.text.TextWatcher;
import android.text.format.Formatter;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.PopupMenu;
import android.widget.TextView;
import android.widget.Toast;

import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.FutureTask;
import java.util.concurrent.TimeUnit;
import java.util.function.Consumer;

import io.github.alextjy.luna.nearby.ShelfStore.Item;
import io.github.alextjy.luna.nearby.ShelfStore.Kind;

public final class ShelfActivity extends Activity {
    private static final int OPEN = 1;
    private static final int CREATE = 2;
    static final int COPY_LIMIT = 128 * 1024;
    private static final ExecutorService IO = Executors.newSingleThreadExecutor();
    static volatile ShelfActivity foreground;

    private final ShelfStore store = ShelfProvider.store();
    private ShelfEditor editor;
    private LinearLayout tabs;
    private ShelfClipboard clipboard;
    private EditText search;
    private ListView items;
    private TextView empty;
    private volatile int generation;
    private String exportName;
    private String exportVersion;
    Kind kind;
    boolean busy;

    int label(Kind tab) {
        return switch (tab) {
            case notes -> R.string.notes;
            case tasks -> R.string.tasks;
            case files -> R.string.files;
            case clipboard -> R.string.clipboard;
            case favorites -> R.string.favorites;
        };
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        K1.page(this, R.layout.shelf);
        findViewById(R.id.create_item).setActivated(true);
        tabs = findViewById(R.id.tabs);
        clipboard = new ShelfClipboard(this);
        items = findViewById(R.id.items);
        search = findViewById(R.id.search);
        empty = findViewById(R.id.empty);
        items.setEmptyView(findViewById(R.id.empty_state));
        items.setItemsCanFocus(true);
        editor = new ShelfEditor(this);
        findViewById(R.id.back).setOnClickListener(v -> finishAfterTransition());
        for (Kind tab : Kind.values()) {
            Button button = K1Views.stackedTab(this, R.style.K1StackedTab, label(tab), icon(tab));
            button.setOnClickListener(v -> select(tab));
            int wrap = ViewGroup.LayoutParams.WRAP_CONTENT;
            tabs.addView(button, new LinearLayout.LayoutParams(wrap, wrap, 1));
        }
        findViewById(R.id.import_item).setOnClickListener(v -> {
            Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("*/*");
            startActivityForResult(pick, OPEN);
        });
        findViewById(R.id.create_item).setOnClickListener(v -> edit(null, "", ""));
        search.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) { refresh(); }
        });
        if (state != null) {
            exportName = state.getString("name");
            exportVersion = state.getString("version");
        }
        select(state == null ? Kind.notes : Kind.valueOf(state.getString("kind")));
        ShelfEditor.Draft draft = (ShelfEditor.Draft) getLastNonConfigurationInstance();
        if (draft != null) editor.show(draft);
        else if (state == null && Intent.ACTION_SEND.equals(getIntent().getAction())) receive(getIntent());
        if (Build.VERSION.SDK_INT >= 33)
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(0, this::back);
    }

    @Override public Object onRetainNonConfigurationInstance() { return editor.snapshot(); }

    @Override protected void onSaveInstanceState(Bundle state) {
        state.putString("kind", kind.name());
        state.putString("name", exportName);
        state.putString("version", exportVersion);
        super.onSaveInstanceState(state);
    }

    @Override protected void onResume() {
        super.onResume();
        foreground = this;
        refresh();
    }

    @Override protected void onPause() {
        clipboard.stop();
        if (foreground == this) foreground = null;
        generation++;
        super.onPause();
    }

    @Override public void onTopResumedActivityChanged(boolean top) {
        super.onTopResumedActivityChanged(top);
        if (!top) clipboard.stop();
    }

    boolean unlocked() {
        return foreground == this && getSystemService(PowerManager.class).isInteractive()
                && !getSystemService(KeyguardManager.class).isKeyguardLocked();
    }

    @Override public void onBackPressed() { back(); }

    private void back() {
        if (editor.active()) editor.cancel();
        else if (!busy) finishAfterTransition();
    }

    void hideKeyboard() {
        WindowInsetsController controller = getWindow().getInsetsController();
        if (controller != null) controller.hide(WindowInsets.Type.ime());
    }

    private int icon(Kind tab) {
        return switch (tab) {
            case notes -> R.drawable.editor;
            case tasks -> R.drawable.tasks;
            case files -> R.drawable.folder;
            case clipboard -> R.drawable.clipboard;
            case favorites -> R.drawable.favorite;
        };
    }

    private void select(Kind next) {
        kind = next;
        findViewById(R.id.sync_clipboard).setVisibility(kind == Kind.clipboard ? View.VISIBLE : View.GONE);
        items.setAdapter(null);
        findViewById(R.id.create_item).setVisibility(kind == Kind.files ? View.GONE : View.VISIBLE);
        for (int i = 0; i < tabs.getChildCount(); i++) {
            Button tab = (Button) tabs.getChildAt(i);
            K1.select(tab, i == kind.ordinal());
        }
        K1Views.emptyIcon(empty, icon(kind));
        K1Views.reveal(findViewById(R.id.tab_scroll), tabs.getChildAt(kind.ordinal()));
        search.setText("");
    }

    void refresh() {
        if (foreground != this || editor.active() || busy) return;
        int requested = ++generation;
        Kind tab = kind;
        String query = search.getText().toString().trim();
        IO.execute(() -> {
            if (generation != requested) return;
            try {
                List<Item> rows = store.list(tab, query);
                runOnUiThread(() -> {
                    if (generation != requested) return;
                    empty.setText(!query.isEmpty() ? R.string.no_match : switch (tab) {
                        case clipboard -> R.string.empty_clip;
                        case favorites -> R.string.empty_favorites;
                        case files -> R.string.empty_files;
                        default -> R.string.empty;
                    });
                    items.setAdapter(new ArrayAdapter<Item>(this, R.layout.shelf_item, rows) {
                        @Override public View getView(int position, View recycled, ViewGroup parent) {
                            View row = recycled == null ? getLayoutInflater().inflate(R.layout.shelf_item, parent, false) : recycled;
                            bind(row, rows.get(position));
                            return row;
                        }
                    });
                });
            } catch (IOException error) {
                runOnUiThread(() -> { if (generation == requested) toast(R.string.failure); });
            }
        });
    }

    private void bind(View row, Item item) {
        ((TextView) row.findViewById(R.id.item_title)).setText(item.title);
        TextView preview = row.findViewById(R.id.preview);
        boolean file = item.kind == Kind.files;
        ((ImageView) row.findViewById(R.id.item_icon)).setImageResource(file ? R.drawable.file : icon(item.kind));
        TextView size = row.findViewById(R.id.file_size);
        size.setVisibility(file ? View.VISIBLE : View.GONE);
        if (file) size.setText(Formatter.formatFileSize(this, item.size));
        preview.setText(item.preview);
        preview.setVisibility(preview.length() == 0 ? View.GONE : View.VISIBLE);
        View more = row.findViewById(R.id.more);
        more.setContentDescription(getString(R.string.more, item.title));
        more.setOnClickListener(v -> menu(more, item));
        row.findViewById(R.id.open_item).setOnClickListener(v -> {
            if (item.kind == Kind.files) menu(more, item);
            else run(() -> store.read(item), doc -> edit(item, doc.title, doc.body));
        });
    }

    private void menu(View anchor, Item item) {
        PopupMenu popup = new PopupMenu(this, anchor);
        popup.setForceShowIcon(true);
        if (item.kind != Kind.files)
            popup.getMenu().add(0, android.R.id.copy, 0, android.R.string.copy).setIcon(R.drawable.copy);
        if (item.kind.clip()) {
            boolean pinned = item.kind == Kind.favorites;
            popup.getMenu().add(0, R.string.favorite, 0, pinned ? R.string.unfavorite : R.string.favorite)
                    .setIcon(pinned ? R.drawable.clipboard : R.drawable.favorite);
        }
        popup.getMenu().add(0, R.string.share, 0, R.string.share).setIcon(R.drawable.shared);
        popup.getMenu().add(0, R.string.export_item, 0, R.string.export_item).setIcon(R.drawable.download);
        popup.getMenu().add(0, R.string.remove, 0, R.string.remove).setIcon(R.drawable.trash);
        popup.setOnMenuItemClickListener(choice -> {
            switch (choice.getItemId()) {
                case android.R.id.copy:
                case R.string.share:
                    run(() -> {
                        deliver(item, choice.getItemId() == android.R.id.copy);
                        return true;
                    }, ignored -> {});
                    break;
                case R.string.favorite:
                    run(() -> store.favorite(item, item.kind != Kind.favorites), this::saved);
                    break;
                case R.string.export_item:
                    exportName = item.name;
                    exportVersion = item.version;
                    startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT)
                            .addCategory(Intent.CATEGORY_OPENABLE).setType(ShelfProvider.mime(item.name))
                            .putExtra(Intent.EXTRA_TITLE, item.name), CREATE);
                    break;
                case R.string.remove:
                    K1.dialog(this, R.string.remove, R.drawable.trash)
                            .setMessage(getString(R.string.remove_prompt, item.title))
                            .setNegativeButton(android.R.string.cancel, null)
                            .setPositiveButton(R.string.remove, (dialog, which) -> run(() -> {
                                store.delete(item);
                                return true;
                            }, ignored -> refresh())).show();
                    break;
                default: return false;
            }
            return true;
        });
        popup.show();
    }

    private void edit(Item item, String title, String body) {
        editor.show(new ShelfEditor.Draft(item, title, body));
    }

    void saved(Item item) {
        select(item.kind);
        Toast.makeText(this, getString(R.string.saved, getString(label(item.kind))), Toast.LENGTH_SHORT).show();
    }

    private void toast(int message) { Toast.makeText(this, message, Toast.LENGTH_SHORT).show(); }

    <T> void run(Callable<T> work, Consumer<T> success) {
        if (busy) return;
        busy = true;
        generation++;
        findViewById(R.id.progress).setVisibility(View.VISIBLE);
        IO.execute(() -> {
            try {
                T result = work.call();
                runOnUiThread(() -> { if (done()) success.accept(result); });
            } catch (Exception error) {
                runOnUiThread(() -> {
                    if (!done()) return;
                    if (error instanceof CopyTooLarge) toast(R.string.copy_large);
                    else if (error instanceof ShelfStore.Conflict && editor.active()) editor.conflict();
                    else if (error instanceof ShelfStore.Conflict) toast(R.string.conflict);
                    else if (error instanceof IllegalArgumentException) toast(R.string.bad_text);
                    else toast(R.string.failure);
                    refresh();
                });
            }
        });
    }

    private boolean done() {
        busy = false;
        if (isDestroyed() || isFinishing()) return false;
        findViewById(R.id.progress).setVisibility(View.INVISIBLE);
        return true;
    }

    @Override public boolean dispatchTouchEvent(MotionEvent event) {
        return busy || super.dispatchTouchEvent(event);
    }

    private static final class CopyTooLarge extends IllegalArgumentException {}

    void deliver(Item item, boolean copy) throws IOException {
        if (copy && item.kind == Kind.files) throw new IllegalArgumentException();
        if (copy && item.size > COPY_LIMIT) throw new CopyTooLarge();
        boolean plain = copy || (item.kind.clip() && item.size <= COPY_LIMIT);
        String text = plain ? store.read(item).body : null;
        if (!plain) store.file(item);
        onMain(() -> {
            if (foreground != this || !hasWindowFocus()) throw new SecurityException();
            if (copy) {
                getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText(getString(R.string.shelf), text));
                if (Build.VERSION.SDK_INT < 33) toast(R.string.copied);
                return null;
            }
            Intent send = new Intent(Intent.ACTION_SEND);
            if (plain) send.setType("text/plain").putExtra(Intent.EXTRA_TEXT, text);
            else {
                Uri uri = ShelfProvider.shareUri(item);
                send.setType(ShelfProvider.mime(item.name)).putExtra(Intent.EXTRA_STREAM, uri);
                send.setClipData(ClipData.newRawUri(item.name, uri));
                send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            }
            startActivity(Intent.createChooser(send, getString(R.string.share)));
            return null;
        });
    }

    void onMain(Callable<Void> operation) throws IOException {
        FutureTask<Void> launch = new FutureTask<>(operation);
        runOnUiThread(launch);
        try {
            launch.get(5, TimeUnit.SECONDS);
        } catch (Exception e) {
            launch.cancel(false);
            if (e instanceof InterruptedException) Thread.currentThread().interrupt();
            throw new IOException(e);
        }
    }

    private void receive(Intent intent) {
        Uri uri;
        String text;
        try {
            uri = intent.getParcelableExtra(Intent.EXTRA_STREAM);
            CharSequence value = intent.getCharSequenceExtra(Intent.EXTRA_TEXT);
            text = value == null ? "" : value.toString();
        } catch (RuntimeException error) {
            toast(R.string.failure);
            return;
        }
        if (uri == null && text.trim().isEmpty()) {
            toast(R.string.bad_text);
            return;
        }
        Kind[] choices = uri != null ? Kind.values()
                : new Kind[]{Kind.notes, Kind.tasks, Kind.clipboard, Kind.favorites};
        String[] labels = new String[choices.length];
        for (int i = 0; i < choices.length; i++) labels[i] = getString(label(choices[i]));
        ArrayAdapter<String> destinations = new ArrayAdapter<>(this, R.layout.choice, labels) {
            @Override public View getView(int position, View recycled, ViewGroup parent) {
                TextView row = (TextView) super.getView(position, recycled, parent);
                K1Views.icon(row, icon(choices[position]), 24);
                return row;
            }
        };
        K1.dialog(this, R.string.receive, R.drawable.shelf)
                .setAdapter(destinations, (dialog, which) -> {
                    select(choices[which]);
                    if (uri != null) load(uri);
                    else edit(null, "", kind == Kind.tasks ? ShelfStore.appendTasks("", text) : text);
                }).setOnCancelListener(dialog -> finish())
                .setNegativeButton(android.R.string.cancel, (dialog, which) -> finish()).show();
    }

    private static void check(Uri uri) {
        if (!"content".equals(uri.getScheme()) || uri.getAuthority() == null
                || ShelfProvider.AUTHORITY.equals(uri.getAuthority())) throw new SecurityException();
    }

    private void load(Uri uri) {
        Kind tab = kind;
        run(() -> {
            check(uri);
            String name = getString(R.string.file_default);
            String column = OpenableColumns.DISPLAY_NAME;
            try (Cursor cursor = getContentResolver().query(uri, new String[]{column}, null, null, null)) {
                if (cursor != null && cursor.moveToFirst() && !cursor.isNull(0)) name = cursor.getString(0);
            }
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                if (in == null) throw new IOException();
                return store.load(tab, name, in);
            }
        }, this::saved);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (request == OPEN) load(uri);
        else if (request == CREATE && exportName != null) {
            Kind tab = kind;
            String name = exportName;
            String version = exportVersion;
            exportName = null;
            run(() -> {
                check(uri);
                FileInputStream source;
                synchronized (store) {
                    Item item = store.current(tab, name, version);
                    source = new FileInputStream(store.file(item));
                }
                try (InputStream in = source; OutputStream out = getContentResolver().openOutputStream(uri, "wt")) {
                    if (out == null) throw new IOException();
                    ShelfStore.copy(in, out, Long.MAX_VALUE);
                }
                return true;
            }, ignored -> toast(R.string.exported));
        }
    }
}
