package io.github.alextjy.luna.nearby;

import design.k1.K1Tokens;

import android.graphics.Paint;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.CheckedTextView;
import android.widget.EditText;
import android.widget.ListView;
import android.widget.TextView;

import java.util.List;

import io.github.alextjy.luna.nearby.ShelfStore.Item;
import io.github.alextjy.luna.nearby.ShelfStore.Kind;
import io.github.alextjy.luna.nearby.ShelfStore.Task;

final class ShelfEditor {
    static final class Draft {
        final Item item;
        final String originalTitle;
        final String originalBody;
        String title;
        String body;
        String task = "";
        boolean markdown;

        Draft(Item item, String title, String body) {
            this.item = item;
            this.originalTitle = this.title = title;
            this.originalBody = this.body = body;
        }
    }

    private final ShelfActivity activity;
    private final View editor;
    private final EditText title;
    private final EditText body;
    private final EditText task;
    private final CheckBox markdown;
    private final ListView checklist;
    private Draft draft;

    ShelfEditor(ShelfActivity activity) {
        this.activity = activity;
        editor = activity.findViewById(R.id.editor);
        title = editor.findViewById(R.id.title);
        body = editor.findViewById(R.id.body);
        task = editor.findViewById(R.id.task);
        markdown = editor.findViewById(R.id.markdown);
        checklist = editor.findViewById(R.id.checklist);
        editor.findViewById(R.id.paste).setOnClickListener(v -> {
            body.requestFocus();
            body.onTextContextMenuItem(android.R.id.pasteAsPlainText);
        });
        editor.findViewById(R.id.cancel).setOnClickListener(v -> cancel());
        editor.findViewById(R.id.save).setOnClickListener(v -> save(draft.item));
        editor.findViewById(R.id.add).setOnClickListener(v -> append());
        task.setOnEditorActionListener((v, action, event) -> {
            append();
            return true;
        });
        markdown.setOnCheckedChangeListener((button, raw) -> {
            if (raw) append();
            mode();
        });
    }

    boolean active() { return draft != null; }

    void show(Draft value) {
        draft = value;
        Kind kind = activity.kind;
        activity.findViewById(R.id.browser).setVisibility(View.GONE);
        editor.setVisibility(View.VISIBLE);
        ((TextView) editor.findViewById(R.id.editor_heading)).setText(activity.label(kind));
        title.setVisibility(kind.document() ? View.VISIBLE : View.GONE);
        title.setText(value.title);
        int font = kind == Kind.notes ? R.font.k1_serif : kind == Kind.tasks ? R.font.k1_mono : R.font.k1_sans;
        body.setTypeface(activity.getResources().getFont(font));
        body.setBackgroundTintList(null);
        body.setBackgroundResource(kind == Kind.notes ? R.color.k1_note_paper : R.color.k1_paper);
        body.setForeground(activity.getDrawable(R.drawable.k1_focus));
        body.setHint(kind.clip() ? R.string.clip_body : kind == Kind.tasks ? R.string.edit_markdown : R.string.note_body);
        body.setText(value.body);
        task.setText(value.task);
        markdown.setVisibility(kind == Kind.tasks ? View.VISIBLE : View.GONE);
        markdown.setChecked(value.markdown);
        editor.findViewById(R.id.paste).setVisibility(kind.clip() ? View.VISIBLE : View.GONE);
        mode();
        if (kind.document()) title.requestFocus();
        else body.requestFocus();
    }

    private void mode() {
        boolean tasks = activity.kind == Kind.tasks && !markdown.isChecked();
        body.setVisibility(tasks ? View.GONE : View.VISIBLE);
        checklist.setVisibility(tasks ? View.VISIBLE : View.GONE);
        editor.findViewById(R.id.task_entry).setVisibility(tasks ? View.VISIBLE : View.GONE);
        if (tasks) renderTasks();
        else {
            checklist.setAdapter(null);
            checklist.setOnItemClickListener(null);
        }
    }

    private void renderTasks() {
        List<Task> rows = ShelfStore.tasks(body.getText().toString());
        checklist.setAdapter(new ArrayAdapter<Task>(activity, R.layout.choice, rows) {
            @Override public View getView(int position, View recycled, ViewGroup parent) {
                CheckedTextView row = (CheckedTextView) super.getView(position, recycled, parent);
                Task entry = rows.get(position);
                row.setText(entry.label.isEmpty() ? activity.getString(R.string.task) : entry.label);
                row.setCompoundDrawablesRelativeWithIntrinsicBounds(R.drawable.k1_check, 0, 0, 0);
                check(row, body.getText().charAt(entry.mark) != ' ');
                return row;
            }
        });
        checklist.setOnItemClickListener((parent, view, position, id) -> {
            Task entry = rows.get(position);
            boolean done = body.getText().charAt(entry.mark) == ' ';
            body.getText().replace(entry.mark, entry.mark + 1, done ? "x" : " ");
            check((CheckedTextView) view, done);
        });
    }

    private static void check(CheckedTextView row, boolean done) {
        row.setChecked(done);
        row.setTextColor(done ? K1Tokens.muted : K1Tokens.text);
        row.setPaintFlags(done ? row.getPaintFlags() | Paint.STRIKE_THRU_TEXT_FLAG
                : row.getPaintFlags() & ~Paint.STRIKE_THRU_TEXT_FLAG);
    }

    private void append() {
        if (task.getText().toString().trim().isEmpty()) return;
        body.setText(ShelfStore.appendTasks(body.getText().toString(), task.getText().toString()));
        task.setText("");
        renderTasks();
        checklist.setSelection(checklist.getCount() - 1);
        task.requestFocus();
    }

    Draft snapshot() {
        if (active()) {
            draft.title = title.getText().toString();
            draft.body = body.getText().toString();
            draft.task = task.getText().toString();
            draft.markdown = markdown.isChecked();
        }
        return draft;
    }

    void cancel() {
        if (activity.busy) return;
        snapshot();
        if (draft.title.equals(draft.originalTitle) && draft.body.equals(draft.originalBody)
                && draft.task.isEmpty()) {
            close();
        } else {
            K1.dialog(activity, R.string.discard, R.drawable.trash).setMessage(R.string.discard_prompt)
                    .setNegativeButton(android.R.string.cancel, null)
                    .setPositiveButton(R.string.discard, (dialog, which) -> close()).show();
        }
    }

    private void save(Item old) {
        append();
        Draft value = snapshot();
        Kind kind = activity.kind;
        activity.run(() -> ShelfProvider.store().save(kind, old, value.title, value.body), item -> {
            close();
            activity.saved(item);
        });
    }

    void conflict() {
        K1.dialog(activity, R.string.save_copy, R.drawable.copy).setMessage(R.string.conflict)
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.save_copy, (dialog, which) -> save(null)).show();
    }

    private void close() {
        draft = null;
        body.setText("");
        title.setText("");
        task.setText("");
        checklist.setAdapter(null);
        checklist.setOnItemClickListener(null);
        editor.setVisibility(View.GONE);
        activity.findViewById(R.id.browser).setVisibility(View.VISIBLE);
        activity.hideKeyboard();
        activity.refresh();
    }
}
