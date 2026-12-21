"""Publish desktop settings and recovery records by replacing a sibling file."""
from contextlib import contextmanager
import os
from pathlib import Path
import tempfile


def record_is_current(open_record):
    """An open file pins the old inode even if a retry publishes identical JSON."""
    try:
        return os.path.samestat(os.fstat(open_record.fileno()), os.lstat(open_record.name))
    except FileNotFoundError:
        return False


@contextmanager
def atomic_output(path):
    path.parent.mkdir(parents=True, exist_ok=True)
    output = tempfile.NamedTemporaryFile(dir=path.parent, delete=False)
    temporary = Path(output.name)
    try:
        with output:
            yield output
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def atomic_write(path, content, *, mode=None):
    with atomic_output(path) as output:
        output.write(content.encode("utf-8") if isinstance(content, str) else content)
        if mode is not None:
            os.fchmod(output.fileno(), mode)
