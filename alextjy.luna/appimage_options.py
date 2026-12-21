"""AppImage launch options and the user's default installation preset."""
import json
import os
from pathlib import Path
import re
import shlex
import stat
import tempfile

from luna_i18n import tr


DEFAULTS = dict(desktop=False, autostart=False, terminal="auto", updates="default",
                arguments="", environment="", directory="", customIcon=False)
COMMON = ("desktop", "terminal", "updates")
LAUNCH = ("arguments", "environment")


def config_home():
    root = Path(os.getenv("XDG_CONFIG_HOME") or Path.home() / ".config")
    if not root.is_absolute():
        raise ValueError(tr("Invalid AppImage installation path."))
    return root


def launch_words(options):
    try:
        arguments = shlex.split(options["arguments"])
    except ValueError as error:
        raise ValueError(tr("Check the quotes and backslashes in the launch arguments.")) from error
    environment = []
    for line in options["environment"].split("\n"):
        if not line.strip():
            continue
        if not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*=.*", line) or not line.isprintable():
            raise ValueError(tr("Enter one environment variable per line in NAME=value format."))
        environment.append(line)
    return environment, arguments


def options_from(values):
    if not isinstance(values, dict) or values.keys() - DEFAULTS.keys():
        raise ValueError(tr("Invalid AppImage options."))
    options = DEFAULTS | values
    if (any(type(options[key]) is not type(value) for key, value in DEFAULTS.items())
            or options["terminal"] not in ("auto", "always", "never")
            or options["updates"] not in ("default", "manual", "file")
            or any(len(options[key]) > 4096 for key in (*LAUNCH, "directory"))
            or not options["arguments"].isprintable() or not options["directory"].isprintable()
            or options["directory"] and not Path(options["directory"]).is_absolute()):
        raise ValueError(tr("Invalid AppImage options."))
    launch_words(options)
    return options


def preset_path():
    return config_home() / "omarchy/luna-appimage-preset.json"


def read_preset():
    path = preset_path()
    if not os.path.lexists(path):
        return {}
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 65536:
        raise ValueError(tr("Invalid AppImage options."))
    saved = json.loads(path.read_text())
    options_from(saved)
    # A preset must never opt other applications into login startup.
    if saved.keys() - set(COMMON + LAUNCH):
        raise ValueError(tr("Invalid AppImage options."))
    return saved


def save_preset(options, include_launch):
    path = preset_path()
    if path.is_symlink() or path.parent.is_symlink():
        raise ValueError(tr("Unexpected link at {0}", path))
    keys = COMMON + LAUNCH if include_launch else COMMON
    saved = {key: options[key] for key in keys}
    if all(value == DEFAULTS[key] for key, value in saved.items()):
        path.unlink(missing_ok=True)
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temp = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd, "w") as out:
            json.dump(saved, out, ensure_ascii=False)
        os.replace(temp, path)
    finally:
        Path(temp).unlink(missing_ok=True)


def read_request(path):
    # The update terminal passes only the path of a private, short-lived file.
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW), "rb") as stream:
        info = os.fstat(stream.fileno())
        if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077
                or info.st_size > 1048576):
            raise ValueError(tr("Invalid AppImage options."))
        request = json.loads(stream.read(1048577))
    if not isinstance(request, dict):
        raise ValueError(tr("Invalid AppImage options."))
    name = request.get("name", "")
    if not isinstance(name, str) or not name.strip() or not name.isprintable() or len(name) > 256:
        raise ValueError(tr("Invalid package name"))
    options = options_from(request.get("options", {}))
    if options["directory"] and not Path(options["directory"]).is_dir():
        raise ValueError(tr("Choose an existing working directory."))
    return request


def desktop_file(folder, app, *, startup=False):
    # Construct our own argv. Never execute the AppDir's Exec or actions.
    name, terminal, options = app["name"], app["terminal"], app["options"]
    program = str(folder / "app.AppImage")
    if not program.isprintable():
        raise ValueError(tr("Invalid AppImage installation path."))

    def quoted(word):
        escaped = re.sub(r'(["$\x60\\])', r'\\\1', word).replace("\\", "\\\\").replace("%", "%%")
        return f'"{escaped}"'

    environment, arguments = launch_words(options)
    directory = options["directory"]
    words = []
    if environment or directory:
        words.append("env")
        # Terminal launchers can ignore Path. Set the directory in argv too.
        if directory:
            words.extend(["-C", directory])
        words.extend(environment)
    if options["terminal"] != "auto":
        terminal = options["terminal"] == "always"
    if startup and terminal:
        # systemd-xdg-autostart-generator runs Exec directly, ignoring Terminal.
        words = ["omarchy-launch-tui", f"--title={name}", *words]
        terminal = False
    command = " ".join(quoted(word) for word in [*words, program, *arguments])
    label = name.replace("\\", "\\\\")
    icon = str(folder / app["icon"]).replace("\\", "\\\\")
    entry = (f"[Desktop Entry]\nType=Application\nName={label}\n"
             f"Exec={command}\nIcon={icon}\nTerminal={str(terminal).lower()}\nCategories=Utility;\n")
    if directory:
        entry += "Path=" + directory.replace("\\", "\\\\") + "\n"
    return entry
