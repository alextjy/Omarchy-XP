"""File operations shared by the Luna installer and its component managers."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

# Installed helpers run from the plugin directory. Load their shared catalog
# from this checkout or the managed theme when running the installer.
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "alextjy.luna"))
from luna_i18n import refresh_language, tr
sys.path.pop(0)


def run(*args, capture=False, **env):
    if args[0] == "sudo" and os.environ.get("LUNA_NON_INTERACTIVE") == "1":
        args = ("sudo", "-n", *args[1:])
    return subprocess.run(args, env=dict(os.environ, **env), check=True, text=True,
                          stdout=subprocess.PIPE if capture else None).stdout


def read_json(path):
    return json.loads(path.read_text()) if path.is_file() else {}


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as stage:
        target = Path(stage) / "data"
        with target.open("w") as output:
            os.fchmod(output.fileno(), 0o600)
            json.dump(value, output, ensure_ascii=False, indent=2)
            output.write("\n")
            output.flush()
            os.fsync(output.fileno())
        os.replace(target, path)


def digest(path):
    if path.is_symlink():
        return "link:" + str(path.readlink())
    if path.is_dir():
        return "dir"
    if path.is_file():
        with path.open("rb") as stream:
            return hashlib.file_digest(stream, "sha256").hexdigest()
    return None


def copy_file(source, target):
    target = Path(target)
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as stage:
        item = Path(stage) / "file"
        shutil.copy2(source, item, follow_symlinks=False)
        os.replace(item, target)
