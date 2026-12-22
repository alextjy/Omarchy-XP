"""One local shelf operation per JSON request. Only the shell owns live edits."""

import fcntl
import json
import mimetypes
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import uuid


FOLDERS = {"notes": "Notes", "tasks": "Tasks", "clipboard": "Clipboard", "files": "Files"}
MAX_TEXT = 2 * 1024 * 1024
SUFFIX = re.compile(r" -- [0-9a-f]{12}$")


def prepare(location):
    if not location.startswith(("/", "~/")):
        raise ValueError
    root = Path(location).expanduser()
    if not root.is_absolute() or not root.name or ".." in root.parts:
        raise ValueError
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    for name in FOLDERS.values():
        folder = root / name
        if folder.is_symlink():
            raise ValueError
        folder.mkdir(mode=0o700, exist_ok=True)
        if not os.access(folder, os.W_OK | os.X_OK):
            raise PermissionError
    return root


def visible_name(folder, name):
    if not name or name in (".", "..") or Path(name).name != name:
        return False
    if folder.name == FOLDERS["files"]:
        return not name.startswith((".luna-copy-", ".shelf-"))
    return not name.startswith(".")


def member(folder, name):
    if not visible_name(folder, name):
        raise ValueError
    path = folder / name
    if path.is_symlink():
        raise ValueError
    return path


def version(path):
    info = path.lstat()
    return f"{info.st_dev}/{info.st_ino}/{info.st_ctime_ns}/{info.st_size}"


def read_text(path, *, newline=None):
    if not path.is_file() or path.is_symlink() or path.stat().st_size > MAX_TEXT:
        raise ValueError
    with path.open(encoding="utf-8", newline=newline) as stream:
        return stream.read()


def prefix(title):
    clean = re.sub(r'[\x00-\x1f\\/:*?"<>|]+', "-", title).strip(" .")
    return clean.encode()[:180].decode(errors="ignore").rstrip() or "Luna"


def publish_new(staged, path):
    """Use the same atomic no-replace rename as the Luna file manager."""
    import ctypes

    at_fdcwd, rename_noreplace = -100, 1
    rename = ctypes.CDLL(None, use_errno=True).renameat2
    rename.argtypes = (ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint)
    if rename(at_fdcwd, os.fsencode(staged), at_fdcwd, os.fsencode(path), rename_noreplace):
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error), path)


def publish(folder, name, data, previous=None, expected=None):
    """Stage beside the destination. A new name never replaces another file."""
    path = folder / name
    with tempfile.NamedTemporaryFile(dir=folder, prefix=".shelf-", delete=False) as stream:
        staged = Path(stream.name)
        try:
            if isinstance(data, Path):
                with data.open("rb") as source:
                    shutil.copyfileobj(source, stream)
            else:
                encoded = data.encode()
                if len(encoded) > MAX_TEXT:
                    raise ValueError
                stream.write(encoded)
            stream.flush()
            os.fsync(stream.fileno())
            # A sync client can change the Markdown file while we stage it.
            if previous and (not previous.is_file() or version(previous) != expected):
                return None
            if path == previous:
                os.replace(staged, path)
            else:
                publish_new(staged, path)
                if previous:
                    previous.unlink()
        finally:
            staged.unlink(missing_ok=True)
    return path


def save(folder, request):
    title = request["title"].strip()
    if not title or "\n" in title or "\r" in title:
        raise ValueError
    old = None
    if request.get("name"):
        candidate = member(folder, request["name"])
        if candidate.suffix.lower() != ".md":
            raise ValueError
        if candidate.is_file() and version(candidate) == request["version"]:
            old = candidate
    token = SUFFIX.search(old.stem) if old else None
    stem = prefix(title)
    name = stem + (token[0] if token else " -- " + uuid.uuid4().hex[:12]) + ".md"
    if (folder / name) != old and os.path.lexists(folder / name):
        name = stem + " -- " + uuid.uuid4().hex[:12] + ".md"
    text = f"# {title}\n\n" + request["body"]
    path = publish(folder, name, text, old, request.get("version"))
    if path is None:
        old = None
        name = stem + " -- " + uuid.uuid4().hex[:12] + ".md"
        path = publish(folder, name, text)
    return {"name": name, "version": version(path), "conflict": bool(request.get("name") and not old)}


def document_title(path, heading):
    if heading.startswith("# ") and heading[2:].strip():
        return heading[2:].strip()
    return SUFFIX.sub("", path.stem)


def document(folder, name):
    path = member(folder, name)
    if path.suffix.lower() != ".md":
        raise ValueError
    stamp = version(path)
    body = read_text(path)
    heading, _, rest = body.partition("\n")
    if heading.startswith("# "):
        body = rest.removeprefix("\n")
    return {"name": name, "version": stamp, "title": document_title(path, heading), "body": body}


def clip(folder, request):
    if "image" in request:
        images = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state") / "omarchy/clipboard-images"
        source = Path(request["image"])
        if source.parent != images or source.is_symlink() or not source.is_file():
            raise ValueError
        if not (mimetypes.guess_type(source)[0] or "").startswith("image/"):
            raise ValueError
        return publish(folder, uuid.uuid4().hex + source.suffix, source)
    text = request["text"]
    if not text.strip():
        raise ValueError
    return publish(folder, prefix(text.splitlines()[0]) + " -- " + uuid.uuid4().hex[:12] + ".txt", text)


def listing(folder, kind, index_only=False):
    rows = []
    for path in folder.iterdir():
        if not visible_name(folder, path.name) or path.is_symlink():
            continue
        try:
            info = path.stat()
            row = {"name": path.name, "version": version(path), "modified": info.st_mtime_ns}
            if kind in ("notes", "tasks"):
                if path.suffix.lower() != ".md" or not path.is_file():
                    continue
                if index_only:
                    with path.open(encoding="utf-8") as source:
                        row["title"] = document_title(path, source.readline(4096))
            elif kind == "clipboard":
                if path.suffix == ".txt":
                    row["text"] = read_text(path, newline="")
                else:
                    mime = mimetypes.guess_type(path)[0] or ""
                    if not mime.startswith("image/") or not path.is_file():
                        continue
                    row.update(type="image", mime=mime, path=str(path))
            else:
                row.update(path=str(path), directory=path.is_dir(), size=info.st_size)
            rows.append(row)
        except (FileNotFoundError, ValueError):
            continue
    return sorted(rows, key=lambda row: row["modified"], reverse=True)


def handle(request):
    root = prepare(request["root"])
    action = request["action"]
    if action == "prepare":
        return {"root": str(root)}
    kind = request["kind"]
    folder = root / FOLDERS[kind]
    # Serialize simultaneous edits on different outputs without a lock file.
    fd = os.open(folder, os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        if action == "save" and kind in ("notes", "tasks"):
            return save(folder, request)
        result = {"folder": str(folder)}
        if action == "trash":
            path = member(folder, request["name"])
            if version(path) != request["version"]:
                raise ValueError
            subprocess.run(["gio", "trash", "--", path], check=True, timeout=8)
        elif (action == "pin" and kind == "clipboard") or (action == "text" and kind == "files"):
            created = clip(folder, request)
            if action == "pin":
                result["pinnedVersion"] = version(created)
        elif action != "load":
            raise ValueError
        rows = listing(folder, kind, request.get("indexOnly"))
        result["items"] = rows
        if kind in ("notes", "tasks") and rows and not request.get("indexOnly"):
            name = request.get("name") if action == "load" else ""
            result["document"] = document(folder, name or rows[0]["name"])
        return result
    finally:
        os.close(fd)


if __name__ == "__main__":
    try:
        print(json.dumps(handle(json.loads(sys.stdin.readline())), ensure_ascii=False))
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError):
        sys.exit(1)
