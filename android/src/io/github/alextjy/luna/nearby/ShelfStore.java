package io.github.alextjy.luna.nearby;

import java.io.BufferedReader;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;
import java.util.UUID;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import static java.nio.charset.StandardCharsets.UTF_8;

/** The app owns this directory. Only explicit imports and exports cross its boundary. */
final class ShelfStore {
    static final int MAX_TEXT = 2 * 1024 * 1024;
    static final Pattern TASK = Pattern.compile("(?m)^[\\t ]*[-*+][\\t ]+\\[([ xX])]([\\t ]*)(.*)$");
    private static final Pattern TOKEN = Pattern.compile(" -- [0-9a-f]{12}$");

    enum Kind {
        notes("Notes"), tasks("Tasks"), files("Files"), clipboard("History"), favorites("Clipboard");

        final String folder;
        Kind(String folder) { this.folder = folder; }
        boolean document() { return this == notes || this == tasks; }
        boolean clip() { return this == clipboard || this == favorites; }
    }

    static final class Conflict extends IOException {}

    static final class Item {
        final Kind kind;
        final String name;
        final String version;
        final long modified;
        final long size;
        final String title;
        final String preview;

        Item(Kind kind, File file, String first, String preview) throws IOException {
            this.kind = kind;
            name = file.getName();
            BasicFileAttributes info = Files.readAttributes(file.toPath(), BasicFileAttributes.class);
            modified = file.lastModified();
            size = info.size();
            version = info.fileKey() + "-" + modified + "-" + size;
            title = kind.document() ? heading(first, name) : kind.clip() ? first : name;
            this.preview = preview;
        }
    }

    static final class Document {
        final String title;
        final String body;

        Document(Kind kind, String name, String text) {
            if (!kind.document()) {
                title = "";
                body = text;
                return;
            }
            text = text.replace("\r\n", "\n").replace('\r', '\n');
            if (text.startsWith("\ufeff")) text = text.substring(1);
            int end = text.indexOf('\n');
            String first = end == -1 ? text : text.substring(0, end);
            title = heading(first, name);
            if (first.startsWith("# ")) {
                text = end == -1 ? "" : text.substring(end + 1);
                if (text.startsWith("\n")) text = text.substring(1);
            }
            body = text;
        }
    }

    static final class Task {
        final int mark;
        final String label;
        final boolean checked;

        Task(Matcher match) {
            mark = match.start(1);
            label = match.group(3);
            checked = !match.group(1).equals(" ");
        }
    }

    static List<Task> tasks(String body) {
        List<Task> list = new ArrayList<>();
        Matcher match = TASK.matcher(body);
        while (match.find()) list.add(new Task(match));
        return list;
    }

    static String appendTasks(String body, String lines) {
        StringBuilder result = new StringBuilder(body);
        for (String line : lines.split("\\r?\\n")) {
            if (line.trim().isEmpty()) continue;
            if (result.length() > 0 && result.charAt(result.length() - 1) != '\n') result.append('\n');
            if (!TASK.matcher(line).matches()) result.append("- [ ] ");
            result.append(line).append('\n');
        }
        return result.toString();
    }

    private final File root;

    ShelfStore(File root) { this.root = root; }

    private synchronized File folder(Kind kind) throws IOException {
        File directory = new File(root, kind.folder);
        if (!directory.isDirectory() && !directory.mkdirs()) throw new IOException();
        return directory;
    }

    private static String heading(String first, String name) {
        if (first.startsWith("# ") && !first.substring(2).trim().isEmpty())
            return first.substring(2).trim();
        int dot = name.lastIndexOf('.');
        return TOKEN.matcher(dot > 0 ? name.substring(0, dot) : name).replaceFirst("");
    }

    private static String clean(String title) {
        String value = title.replaceAll("[\\x00-\\x1f\\\\/:*?\"<>|]+", "-").replaceAll("^[ .]+|[ .]+$", "");
        int end = Math.min(value.length(), 180);
        while (end > 0 && (Character.isHighSurrogate(value.charAt(end - 1))
                || value.substring(0, end).getBytes(UTF_8).length > 180)) end--;
        String result = value.substring(0, end).trim();
        return result.isEmpty() ? "Luna" : result;
    }

    private static Item describe(Kind kind, File file) throws IOException {
        if (kind == Kind.files) return new Item(kind, file, "", "");
        char[] sample = new char[512];
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(new FileInputStream(file), UTF_8))) {
            int n = reader.read(sample);
            String text = new String(sample, 0, Math.max(0, n));
            int end = text.indexOf('\n');
            String first = end < 0 ? text : text.substring(0, end);
            String rest = end < 0 ? "" : text.substring(end + 1).trim();
            if (kind.clip() && first.trim().isEmpty()) return new Item(kind, file, text.trim(), "");
            return new Item(kind, file, first, rest);
        }
    }

    synchronized List<Item> list(Kind kind, String query) throws IOException {
        List<Item> items = new ArrayList<>();
        File[] files = folder(kind).listFiles();
        if (files == null) throw new IOException();
        String needle = query.toLowerCase(Locale.ROOT);
        for (File file : files) {
            if (!file.isFile() || file.getName().startsWith(".shelf-")) continue;
            Item item = describe(kind, file);
            if (needle.isEmpty() || item.title.toLowerCase(Locale.ROOT).contains(needle)
                    || (kind.clip() && text(file).toLowerCase(Locale.ROOT).contains(needle))) items.add(item);
        }
        items.sort(Comparator.comparingLong((Item item) -> item.modified).reversed());
        return items;
    }

    synchronized Item current(Kind kind, String name, String version) throws IOException {
        if (name.isEmpty() || name.contains("/") || name.equals(".") || name.equals("..")
                || name.startsWith(".shelf-") || name.indexOf('\0') >= 0) throw new IllegalArgumentException();
        File file = new File(folder(kind), name);
        if (!file.isFile()) throw new Conflict();
        Item item = describe(kind, file);
        if (!item.version.equals(version)) throw new Conflict();
        return item;
    }

    synchronized File file(Item item) throws IOException {
        current(item.kind, item.name, item.version);
        return new File(folder(item.kind), item.name);
    }

    synchronized Document read(Item item) throws IOException {
        if (item.kind == Kind.files) throw new IllegalArgumentException();
        return new Document(item.kind, item.name, text(file(item)));
    }

    private static String text(File file) throws IOException {
        try (InputStream in = new FileInputStream(file)) {
            return text(in);
        }
    }

    private static String text(InputStream in) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        copy(in, bytes, MAX_TEXT);
        try {
            String value = UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes.toByteArray())).toString();
            if (value.indexOf('\0') >= 0) throw new IllegalArgumentException();
            return value;
        } catch (CharacterCodingException error) {
            throw new IllegalArgumentException(error);
        }
    }

    static void copy(InputStream in, OutputStream out, long limit) throws IOException {
        byte[] buffer = new byte[32768];
        long total = 0;
        int n;
        while ((n = in.read(buffer)) != -1) {
            total += n;
            if (total > limit) throw new IllegalArgumentException();
            out.write(buffer, 0, n);
        }
    }

    synchronized Item save(Kind kind, Item previous, String title, String body) throws IOException {
        title = title.trim();
        if (kind == Kind.files || (previous != null && previous.kind != kind)
                || title.contains("\n") || title.contains("\r") || title.indexOf('\0') >= 0
                || body.indexOf('\0') >= 0 || (kind.document() ? title.isEmpty() : body.trim().isEmpty()))
            throw new IllegalArgumentException();
        String value = kind.document() ? "# " + title + "\n\n" + body : body;
        byte[] bytes = value.getBytes(UTF_8);
        if (bytes.length > MAX_TEXT) throw new IllegalArgumentException();
        File directory = folder(kind);
        File target;
        if (previous == null) {
            String stem = kind.document() ? title : body.split("\\r?\\n", 2)[0];
            String token = UUID.randomUUID().toString().replace("-", "").substring(0, 12);
            target = new File(directory, clean(stem) + " -- " + token + (kind.document() ? ".md" : ".txt"));
            if (target.exists()) throw new Conflict();
        } else {
            target = file(previous);
        }
        return publish(kind, target, new ByteArrayInputStream(bytes));
    }

    Item load(Kind kind, String name, InputStream in) throws IOException {
        if (kind != Kind.files) {
            Document doc = new Document(kind, name, text(in));
            return save(kind, null, doc.title, doc.body);
        }
        return publish(kind, new File(folder(kind), clean(name)), in);
    }

    private File available(File target) {
        String safe = target.getName();
        int dot = safe.lastIndexOf('.');
        String stem = dot > 0 ? safe.substring(0, dot) : safe;
        String extension = safe.substring(stem.length());
        for (int n = 2; target.exists(); n++)
            target = new File(target.getParentFile(), stem + " (" + n + ")" + extension);
        return target;
    }

    private Item publish(Kind kind, File target, InputStream in) throws IOException {
        File pending = File.createTempFile(".shelf-", ".tmp", target.getParentFile());
        try {
            try (FileOutputStream out = new FileOutputStream(pending)) {
                copy(in, out, Long.MAX_VALUE);
                out.getFD().sync();
            }
            // A document provider may stream slowly. Serialize only the final file publication.
            synchronized (this) {
                if (kind == Kind.files) target = available(target);
                Files.move(pending.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE);
                return describe(kind, target);
            }
        } finally {
            pending.delete();
        }
    }

    synchronized Item favorite(Item item, boolean enabled) throws IOException {
        if (!item.kind.clip()) throw new IllegalArgumentException();
        File source = file(item);
        Kind kind = enabled ? Kind.favorites : Kind.clipboard;
        if (item.kind == kind) return item;
        File target = new File(folder(kind), item.name);
        if (target.exists()) throw new Conflict();
        Files.move(source.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE);
        return describe(kind, target);
    }

    synchronized void delete(Item item) throws IOException {
        Files.delete(file(item).toPath());
    }
}
