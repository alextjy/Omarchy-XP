package io.github.alextjy.luna.nearby;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.List;

import io.github.alextjy.luna.nearby.ShelfStore.Item;
import io.github.alextjy.luna.nearby.ShelfStore.Kind;

import static java.nio.charset.StandardCharsets.UTF_8;

public final class ShelfStoreTest {
    private interface Action { void run() throws IOException; }

    private static void rejects(Class<? extends Exception> type, Action action) throws IOException {
        try {
            action.run();
        } catch (IOException | RuntimeException error) {
            if (type.isInstance(error)) return;
            throw error;
        }
        throw new AssertionError(type.getName());
    }

    private static void check(boolean value) {
        if (!value) throw new AssertionError();
    }

    private static ByteArrayInputStream input(String text) {
        return new ByteArrayInputStream(text.getBytes(UTF_8));
    }

    public static void main(String[] args) throws IOException {
        Path root = Files.createTempDirectory("shelf");
        try {
            ShelfStore store = new ShelfStore(root.toFile());
            Item note = store.save(Kind.notes, null, "小记 / One", "First");
            check(note.name.matches("小记 - One -- [0-9a-f]{12}\\.md"));
            check(Files.readString(store.file(note).toPath()).equals("# 小记 / One\n\nFirst"));
            Item duplicate = store.save(Kind.notes, null, "小记 / One", "First");
            check(!duplicate.name.equals(note.name));
            Item revised = store.save(Kind.notes, note, "改名", "Other");
            rejects(ShelfStore.Conflict.class, () -> store.delete(note));
            rejects(ShelfStore.Conflict.class, () -> store.save(Kind.notes, note, "Stale", ""));
            check(store.read(revised).title.equals("改名"));
            check(store.read(revised).body.equals("Other"));
            check(store.list(Kind.notes, "改").size() == 1);

            String body = "Intro\n  * [X] done\n+ [ ]  keep spacing\n";
            Item tasks = store.load(Kind.tasks, "list.md", input("\ufeff# List\r\n\r\n" + body));
            check(store.read(tasks).body.equals(body));
            List<ShelfStore.Task> rows = ShelfStore.tasks(body);
            check(rows.size() == 2 && rows.get(0).checked && !rows.get(1).checked);
            check(rows.get(1).label.equals("keep spacing"));
            check(body.charAt(rows.get(1).mark) == ' ');
            check(ShelfStore.appendTasks(body, "new\r\n- [x] finished\n").equals(body + "- [ ] new\n- [x] finished\n"));
            Item plain = store.load(Kind.notes, "Book -- 001122334455.md", input("plain\n"));
            check(store.read(plain).title.equals("Book") && store.read(plain).body.equals("plain\n"));

            Item clip = store.save(Kind.clipboard, null, "", "  Sample\r\nTwo  ");
            Item favorite = store.favorite(clip, true);
            check(store.list(Kind.clipboard, "").isEmpty());
            check(store.list(Kind.favorites, "TWO").size() == 1);
            check(store.read(favorite).body.equals("  Sample\r\nTwo  "));
            store.delete(store.favorite(favorite, false));
            check(store.list(Kind.clipboard, "").isEmpty());

            Item file = store.load(Kind.files, "../one.bin", input("one"));
            check(store.file(file).getParentFile().equals(root.resolve("Files").toFile()));
            Item second = store.load(Kind.files, "../one.bin", input("two"));
            check(!second.name.equals(file.name));
            check(Files.readString(store.file(file).toPath()).equals("one"));
            rejects(IOException.class, () -> store.load(Kind.files, "broken", new InputStream() {
                @Override public int read() throws IOException { throw new IOException(); }
            }));
            check(root.resolve("Files").toFile().list().length == 2);
            rejects(IllegalArgumentException.class, () -> store.current(Kind.files, "../one.bin", file.version));
            rejects(IllegalArgumentException.class, () -> store.load(Kind.notes, "bad.md",
                    new ByteArrayInputStream(new byte[]{(byte) 0xff})));
            rejects(IllegalArgumentException.class, () -> store.save(Kind.clipboard, null, "", "  \n"));
            rejects(IllegalArgumentException.class, () -> store.save(Kind.notes, null, "A\nB", ""));
            rejects(IllegalArgumentException.class, () -> store.save(Kind.notes, revised, "Large",
                    "😃".repeat(ShelfStore.MAX_TEXT / 4)));
            check(store.read(revised).body.equals("Other"));
        } finally {
            try (var files = Files.walk(root)) {
                for (File file : files.sorted(Comparator.reverseOrder()).map(Path::toFile).toList())
                    Files.delete(file.toPath());
            }
        }
    }
}
