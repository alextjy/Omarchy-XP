"""User-local AppImage installations, launchers and update transactions."""
import base64
import configparser
from contextlib import contextmanager
import ctypes
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import time
from urllib.parse import urlsplit
import uuid

from appimage_updates import fetch, inspect_image, latest, update_source
from appimage_options import (DEFAULTS, config_home, desktop_file, options_from, read_preset, read_request,
                              save_preset)
from luna_i18n import tr


def data_home():
    return Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")


def library():
    root = data_home() / "omarchy-xp/appimages"
    if not root.is_absolute() or root.is_symlink() or root.parent.is_symlink():
        raise ValueError(tr("Invalid AppImage installation path."))
    return root


def app_dir(name):
    return library() / hashlib.sha256(name.casefold().encode()).hexdigest()[:32]


def launcher(folder):
    parent = data_home() / "applications"
    if parent.is_symlink():
        raise ValueError(tr("Unexpected link at {0}", parent))
    return parent / f"luna-appimage-{folder.name}.desktop"


def startup_entry(folder):
    startup = config_home() / "autostart"
    if startup.is_symlink():
        raise ValueError(tr("Unexpected link at {0}", startup))
    return startup / launcher(folder).name


def owned_link(entry, target):
    return entry.is_symlink() and entry.readlink() == target


def entries(folder, options):
    links = {launcher(folder): folder / "launcher.desktop"}
    if options["autostart"]:
        links[startup_entry(folder)] = folder / "startup.desktop"
    return links


def desktop_shortcut(folder, action):
    # Only the desktop owns the shortcut list and can merge with live edits.
    try:
        result = subprocess.run(["omarchy-shell", "alextjy.luna", "appImageShortcut",
                                 launcher(folder).stem, action], capture_output=True, timeout=3)
        if result.returncode == 0:
            reply = result.stdout.strip()
            if action == "status" and reply in (b"yes", b"no"):
                return reply == b"yes"
            if reply == b"ok":
                return
    except (OSError, subprocess.TimeoutExpired):
        pass
    if action != "status":
        print(tr("Could not change the desktop shortcut. Check the desktop shortcut settings."), file=sys.stderr)


def identity(info):
    # Matches Files::identity in the file picker.
    seconds, nanos = divmod(info.st_ctime_ns, 1_000_000_000)
    return f"{info.st_dev}/{info.st_ino}/{seconds}/{nanos}"


def metadata(path, offset):
    program = Path.home() / ".local/state/omarchy/luna-files/luna-files"
    if not offset or not program.is_file():
        return {}, b""
    try:
        result = subprocess.run([program, "--appimage-metadata", str(offset), path],
                                capture_output=True, timeout=12, check=True)
        data = json.loads(result.stdout)
        desktop = configparser.ConfigParser(interpolation=None, strict=False)
        desktop.read_string(data.get("desktop", ""))
        icon = base64.b64decode(data.get("icon", ""))
        return desktop["Desktop Entry"], icon
    except (OSError, ValueError, KeyError, subprocess.SubprocessError, configparser.Error):
        return {}, b""


def source_description(source):
    if not source:
        return tr("Use Update from file for this AppImage.")
    kind, *parts = source.split("|")
    location = f"github.com/{parts[0]}/{parts[1]} ({parts[2]})" if kind == "gh-releases-zsync" else parts[0]
    return tr("Update source: {0}", location)


def file_version(filename):
    stem = re.sub(r"[-_. ](?:x86_64|amd64|aarch64|arm64|i[36]86)$", "", Path(filename).stem, flags=re.I)
    match = re.search(r"[-_ ]v?(\d+(?:\.\d+)+(?:[-+][\w.]+)?)$", stem)
    return (stem[:match.start()], match[1]) if match else (stem, "")


def details(path, offset, filename):
    desktop, icon = metadata(path, offset)
    stem, version = file_version(filename)
    name = desktop.get("Name", "").strip()
    if not name or not name.isprintable() or len(name) > 256:
        name = stem.strip()
    version = desktop.get("X-AppImage-Version", version).strip()
    if not version.isprintable() or len(version) > 200:
        version = ""
    if not icon.startswith(b"\x89PNG\r\n\x1a\n"):
        icon = Path(__file__).with_name("art").joinpath("app.png").read_bytes()
    return name, version, desktop.get("Terminal", "").lower() == "true", icon


def dialog_data(name, version, terminal, icon, source, location):
    try:
        preset = read_preset()
        warning = ""
    except (ValueError, OSError):
        preset = {}
        warning = tr("Could not read the AppImage preset.")
    return dict(name=name, version=version, terminal=terminal, icon=base64.b64encode(icon).decode(),
                location=str(location), source=source_description(source), online=bool(source),
                preset=preset, defaults=DEFAULTS, warning=warning)


def preview(path, expected):
    with selected_file(path, expected) as stream:
        _, offset, info = inspect_image(Path(f"/proc/self/fd/{stream.fileno()}"))
        return dialog_data(*details(path, offset, path.name), update_source(info), library())


def installed_defaults(folder, app):
    if "terminal" in app and not app["options"]["customIcon"]:
        return app["terminal"], (folder / app["icon"]).read_bytes()
    binary = folder / "app.AppImage"
    _, offset, _ = inspect_image(binary)
    _, _, terminal, icon = details(binary, offset, binary.name)
    if not app["options"]["customIcon"]:
        icon = (folder / app["icon"]).read_bytes()
    return app.get("terminal", terminal), icon


def settings(app):
    folder = library() / app["id"]
    revision = identity((folder / "record.json").stat())
    verify(folder, app)
    terminal, icon = installed_defaults(folder, app)
    data = dialog_data(app["name"], app["version"], terminal, icon, update_source(app["source"]), folder)
    options = app["options"].copy()
    if options["customIcon"]:
        data["customIcon"] = base64.b64encode((folder / app["icon"]).read_bytes()).decode()
    desktop = desktop_shortcut(folder, "status")
    if desktop is not None:
        options["desktop"] = desktop
    if options["autostart"]:
        options["autostart"] = owned_link(startup_entry(folder), folder / "startup.desktop")
    return dict(data, options=options, revision=revision)


def version_label(version, checksum):
    short = checksum[:10]
    return f"{version} · {short}" if version else short


def older_version(app, version):
    # Rolling builds can be identified only by the publisher's checksum.
    current = app["version"].partition(" · ")[0]
    if not all(re.fullmatch(r"v?\d+(?:\.\d+){1,5}", value) for value in (current, version)):
        return False

    def parts(value):
        numbers = list(map(int, value.lstrip("v").split(".")))
        return numbers + [0] * (6 - len(numbers))

    return parts(version) < parts(current)


def record(folder):
    path = folder / "record.json"
    if (folder.parent != library() or folder.is_symlink() or path.is_symlink()
            or not path.is_file() or path.stat().st_size > 65536):
        raise ValueError(tr("Invalid installation record for {0}", folder))
    data = json.loads(path.read_text())
    if (not isinstance(data, dict) or not isinstance(data.get("name"), str)
            or not re.fullmatch("[0-9a-f]{32}", folder.name)
            or (data["id"] if "id" in data else app_dir(data["name"]).name) != folder.name
            or not isinstance(data.get("terminal", False), bool)
            or not isinstance(data.get("icon", ""), str)
            or not re.fullmatch(r"icon(?:-[0-9a-f]{16})?\.png", data.get("icon", "icon.png"))
            or not all(isinstance(data.get(key), str) for key in ("version", "source", "sha1", "arch"))
            or not data["name"].isprintable() or not 0 < len(data["name"]) <= 256
            or not data["version"].isprintable() or not 0 < len(data["version"]) <= 256
            or not re.fullmatch(r"[0-9a-f]{40}", data["sha1"])
            or type(data.get("size")) is not int or not 0 <= data["size"] <= (1 << 63) - 1
            or not isinstance(data.get("files"), dict)):
        raise ValueError(tr("Invalid installation record for {0}", folder))
    data["id"] = folder.name
    data.setdefault("icon", "icon.png")
    data["options"] = options_from(data.get("options", {}))
    return data


def records(errors=None):
    try:
        folders = sorted(library().glob("[0-9a-f]*"))
    except (ValueError, OSError) as error:
        if errors is None:
            raise
        errors.append(str(error))
        return
    for folder in folders:
        if not re.fullmatch("[0-9a-f]{32}", folder.name):
            continue
        try:
            yield record(folder)
        except (ValueError, OSError) as error:
            if errors is not None:
                errors.append(str(error))


def installed():
    errors = []
    for app in records(errors):
        mode = app["options"]["updates"]
        source = "" if mode == "file" else update_source(app["source"])
        description = source_description(source)
        if source and mode == "manual":
            description = tr("Manual installation only. {0}", description)
        yield dict(id=app["id"], name=app["name"], version=app["version"], description=description,
                   sizeBytes=app["size"], size=f"{app['size'] / 1048576:.2f} MiB",
                   removable=True, updatable=bool(source), icon=str(library() / app["id"] / app["icon"]))
    if errors:
        raise ValueError("\n".join(errors))


def named(name):
    return next((app for app in records() if app["name"].casefold() == name.casefold()), None)


def selected(name, version):
    app = named(name)
    if not app or app["name"] != name or app["version"] != version:
        raise ValueError(tr("Cannot change {0}. Refresh the package list.", name))
    return app


def verify(folder, app):
    # The entire directory is exchanged on update. Never discard unrelated files.
    files = {"app.AppImage", app["icon"], "launcher.desktop"}
    if app["options"]["autostart"]:
        files.add("startup.desktop")
    if (record(folder) != app or set(app["files"]) != files
            or {path.name for path in folder.iterdir()} != files | {"record.json"}
            or any((folder / key).is_symlink() or identity((folder / key).lstat()) != app["files"][key]
                   for key in files)):
        raise ValueError(tr("The installed files for {0} have changed.", app["name"]))


def exchange(stage, folder):
    # The other revision stays in the temporary directory until commit.
    rename = ctypes.CDLL(None, use_errno=True).renameat2
    at_fdcwd, exchange_dirs = -100, 2
    if rename(at_fdcwd, os.fsencode(stage), at_fdcwd, os.fsencode(folder), exchange_dirs):
        code = ctypes.get_errno()
        raise OSError(code, os.strerror(code))


def sync_startup(folder, enabled):
    entry = startup_entry(folder)
    target = folder / "startup.desktop"
    if owned_link(entry, target):
        if not enabled:
            entry.unlink()
    elif enabled:
        entry.parent.mkdir(parents=True, exist_ok=True)
        entry.symlink_to(target)


def publish(stage, app, previous, *, configuring=False):
    folder = library() / app["id"]
    if previous:
        verify(folder, previous)
        exchange(stage, folder)
        try:
            # DesktopEntries watches the applications directory. Exchanging
            # the directory behind the link alone does not trigger a rescan.
            menu = launcher(folder)
            if owned_link(menu, folder / "launcher.desktop"):
                os.utime(menu, follow_symlinks=False)
            if configuring and (previous["options"]["autostart"] or app["options"]["autostart"]):
                sync_startup(folder, app["options"]["autostart"])
        except (ValueError, OSError):
            exchange(stage, folder)
            raise
        return

    links = entries(folder, app["options"])
    conflict = tr("This AppImage already exists. Select it and use Update from file.")
    missing = []
    for entry, target in links.items():
        entry.parent.mkdir(parents=True, exist_ok=True)
        if not os.path.lexists(entry):
            missing.append(entry)
        elif not owned_link(entry, target):
            raise ValueError(conflict)

    # Completing an interrupted install must not change the existing settings.
    fresh = not os.path.lexists(folder)
    if not fresh:
        existing = record(folder)
        verify(folder, existing)
        if (not missing or existing["name"] != app["name"] or existing["sha1"] != app["sha1"]
                or existing["options"] != app["options"]):
            raise ValueError(conflict)
    else:
        stage.rename(folder)
    created = []
    try:
        for entry in missing:
            entry.symlink_to(links[entry])
            created.append(entry)
    except OSError:
        for entry in created:
            if owned_link(entry, links[entry]):
                entry.unlink()
        if fresh:
            folder.rename(stage)
        raise


def auto_enabled():
    try:
        config = config_home() / "omarchy"
        settings = json.loads((config / "luna-settings.json").read_text())
        shell = json.loads((config / "shell.json").read_text())
        if (settings.get("autoUpdateAppImages") is not True or settings.get("updateInterval") == 0
                or not isinstance(shell, dict) or "alextjy.luna" not in shell):
            return False
        power = subprocess.run(["busctl", "get-property", "org.freedesktop.UPower", "/org/freedesktop/UPower",
                                "org.freedesktop.UPower", "OnBattery"], capture_output=True, timeout=5)
        if power.returncode or power.stdout.strip() != b"b false":
            return False
        result = subprocess.run(["omarchy-shell", "lock", "isLocked"], capture_output=True, timeout=5)
        return result.returncode == 0 and result.stdout.strip() == b"false"
    except (ValueError, OSError, TypeError, AttributeError, subprocess.TimeoutExpired):
        return False


@contextmanager
def selected_file(path, expected):
    if not path.is_absolute() or path.suffix.lower() != ".appimage" or not path.name.isprintable():
        raise ValueError(tr("Invalid AppImage file."))
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as src:
        info = os.fstat(src.fileno())
        if not stat.S_ISREG(info.st_mode) or identity(info) != expected:
            raise ValueError(tr("The selected AppImage has changed. Choose it again."))
        yield src
        if identity(os.fstat(src.fileno())) != expected:
            raise ValueError(tr("The selected AppImage has changed. Choose it again."))


def install_id(name):
    # Old installations used the initial name as the directory key. Keep that
    # key on rename, even if a second app later takes the original name.
    existing = named(name)
    if existing:
        return existing["id"]
    folder = app_dir(name)
    if os.path.lexists(folder):
        record(folder)
        return uuid.uuid4().hex
    return folder.name


def write_settings(stage, app, icon, request):
    folder = library() / app["id"]
    if app["options"]["customIcon"] and request is not None:
        icon = base64.b64decode(request.get("icon", ""), validate=True)
        if not icon.startswith(b"\x89PNG\r\n\x1a\n"):
            raise ValueError(tr("Invalid AppImage icon."))
    # Qt caches images by URL, so a changed icon needs a different path.
    app["icon"] = "icon-" + hashlib.sha256(icon).hexdigest()[:16] + ".png"
    (stage / app["icon"]).write_bytes(icon)
    (stage / "launcher.desktop").write_text(desktop_file(folder, app))
    if app["options"]["autostart"]:
        (stage / "startup.desktop").write_text(desktop_file(folder, app, startup=True))
    app["files"] = {item.name: identity(item.stat()) for item in stage.iterdir()}
    (stage / "record.json").write_text(json.dumps(app, ensure_ascii=False))


def apply_preferences(app, request, had_shortcut=False):
    options = app["options"]
    if options["desktop"] != had_shortcut:
        desktop_shortcut(library() / app["id"], "add" if options["desktop"] else "remove")
    if request.get("savePreset") is True:
        try:
            save_preset(options, request.get("includeLaunch") is True)
        except (OSError, ValueError) as error:
            print(tr("Could not save the AppImage preset. {0}", error), file=sys.stderr)


def validate_edit(previous, request):
    folder = library() / previous["id"]
    verify(folder, previous)
    if request.get("revision") != identity((folder / "record.json").stat()):
        raise ValueError(tr("Cannot change {0}. Refresh the package list.", previous["name"]))
    name = request["name"].strip()
    if name.casefold() != previous["name"].casefold() and named(name):
        raise ValueError(tr("Another AppImage already uses this name."))
    options = options_from(request["options"])
    if options["autostart"]:
        entry = startup_entry(folder)
        if os.path.lexists(entry) and not owned_link(entry, folder / "startup.desktop"):
            raise ValueError(tr("Another login entry already exists. Turn off Start when I log in."))
    return dict(previous, name=name, options=options)


def configure(previous, request):
    app = validate_edit(previous, request)
    folder = library() / app["id"]
    app["terminal"], icon = installed_defaults(folder, previous)
    with tempfile.TemporaryDirectory(dir=library(), prefix=".configure-") as temp:
        stage = Path(temp)
        # A hard link would change the recorded ctime of the original binary,
        # including on rollback. Use the filesystem's copy-on-write when available.
        shutil.copy2(folder / "app.AppImage", stage / "app.AppImage")
        write_settings(stage, app, icon, request)
        publish(stage, app, previous, configuring=True)
    apply_preferences(app, request, request.get("hadShortcut", previous["options"]["desktop"]))
    print(tr("Saved settings for {0}", app["name"]))


def install(path=None, expected="", previous=None, release=None, automatic=False, request=None):
    request = request or {}
    options = previous["options"] if previous else options_from(request.get("options", {}))
    if automatic and (not previous or options["updates"] != "default"):
        raise ValueError(tr("Automatic AppImage update paused."))
    root = library()
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root, prefix=".install-") as temp:
        stage = Path(temp)
        binary = stage / "app.AppImage"
        if release:
            filename = release.filename
            fetch(release.url, output=binary, limit=release.size)
        else:
            filename = path.name
            with selected_file(path, expected) as src, binary.open("wb") as dest:
                shutil.copyfileobj(src, dest, 1024 * 1024)

        arch, offset, info = inspect_image(binary)
        source = update_source(info)
        with binary.open("rb") as stream:
            sha1 = hashlib.file_digest(stream, "sha1").hexdigest()
        size = binary.stat().st_size
        if release:
            if size != release.size or sha1 != release.sha1 or source != previous["source"]:
                raise ValueError(tr("AppImage update verification failed."))
            if release.sha256:
                with binary.open("rb") as stream:
                    if hashlib.file_digest(stream, "sha256").hexdigest() != release.sha256:
                        raise ValueError(tr("AppImage update verification failed."))
        if previous and arch != previous["arch"]:
            raise ValueError(tr("The AppImage architecture has changed."))

        name, version, terminal, icon = details(binary, offset, filename)
        name = previous["name"] if previous else request.get("name", name).strip()
        if not name or not name.isprintable() or len(name) > 256:
            raise ValueError(tr("Invalid package name"))
        if release and older_version(previous, version):
            raise ValueError(tr("The publisher offers an older AppImage version."))
        binary.chmod(0o755)
        app = dict(id=previous["id"] if previous else install_id(name), name=name,
                   version=version_label(version, sha1), sha1=sha1, source=source,
                   arch=arch, size=size, terminal=terminal, options=options)
        if previous and options["customIcon"]:
            icon = (root / previous["id"] / previous["icon"]).read_bytes()
        write_settings(stage, app, icon, None if previous else request)
        if automatic and not auto_enabled():
            raise ValueError(tr("Automatic AppImage update paused."))
        publish(stage, app, previous)
    print(tr("Installed {0} ({1})", name, app["version"]))
    if not previous:
        apply_preferences(app, request)


def remove(app):
    folder = library() / app["id"]
    links = entries(folder, app["options"])
    verify(folder, app)
    with tempfile.TemporaryDirectory(dir=library(), prefix=".remove-") as temp:
        removed = Path(temp) / "removed"
        folder.rename(removed)
        deleted = []
        try:
            for entry, target in links.items():
                if owned_link(entry, target):
                    entry.unlink()
                    deleted.append(entry)
        except OSError:
            removed.rename(folder)
            for entry in deleted:
                if not os.path.lexists(entry):
                    entry.symlink_to(links[entry])
            raise
    if app["options"]["desktop"]:
        desktop_shortcut(folder, "remove")
    print(tr("Uninstalled {0}", app["name"]))


def available(app):
    if app["options"]["updates"] == "file":
        raise ValueError(tr("Use Update from file for this AppImage."))
    release = latest(app["source"])
    if release.sha1 == app["sha1"]:
        return None, ""
    _, version = file_version(release.filename)
    if older_version(app, version):
        raise ValueError(tr("The publisher offers an older AppImage version."))
    return release, version_label(version[:200], release.sha1)


def check(automatic=False, *, details=None):
    # Discover all pending versions before downloads start consuming the time
    # budget for the other apps. The lock serializes the subsequent installs.
    pending = []
    eligible = []
    errors = []
    deadline = time.monotonic() + 60
    for app in records(errors):
        if app["options"]["updates"] == "file" or not update_source(app["source"]):
            continue
        name, version = app["name"], app["version"]
        try:
            if time.monotonic() > deadline:
                raise ValueError(tr("timeout"))
            release, label = available(app)
            if release:
                item = [name, version, label]
                pending.append(item)
                if details is not None:
                    details[name] = dict(repository=urlsplit(release.url).hostname, downloadSize=f"{release.size} B")
                if app["options"]["updates"] == "default":
                    eligible.append(item)
        except (OSError, ValueError, KeyError, AttributeError, TypeError) as error:
            errors.append(f"{name}: {error}")
    result = {"items": pending}
    if automatic:
        for item in eligible:
            if not auto_enabled():
                break
            command = ["omarchy-update-lock", "run", sys.executable, "-B", __file__, "auto", *item]
            try:
                run = subprocess.run(command, capture_output=True, text=True)
                if run.returncode:
                    raise ValueError((run.stderr or run.stdout).strip()[:300] or tr("exit {0}", run.returncode))
                pending.remove(item)
                result.setdefault("updated", []).append(item[0])
            except (OSError, ValueError) as error:
                errors.append(f"{item[0]}: {error}")
    result["error"] = "\n".join(errors)[:1000]
    return result


def main(args):
    match args:
        case ["preview", file, expected]:
            print(json.dumps(preview(Path(file), expected), ensure_ascii=False))
        case ["settings", name, version]:
            print(json.dumps(settings(selected(name, version)), ensure_ascii=False))
        case ["validate", options]:
            read_request(options)
        case ["validate", options, name, version]:
            validate_edit(selected(name, version), read_request(options))
        case ["install", file, expected]:
            install(Path(file), expected)
        case ["install", file, expected, "--options", options]:
            install(Path(file), expected, request=read_request(options))
        case ["configure", name, version, "--options", options]:
            configure(selected(name, version), read_request(options))
        case ["replace", file, expected, name, version]:
            install(Path(file), expected, selected(name, version))
        case ["remove", name, version]:
            remove(selected(name, version))
        case ["update" | "auto", name, version, target]:
            app = selected(name, version)
            verify(library() / app["id"], app)
            if args[0] == "auto" and app["options"]["updates"] != "default":
                raise ValueError(tr("Automatic AppImage update paused."))
            release, label = available(app)
            if not release or label != target:
                raise ValueError(tr("Cannot change {0}. Refresh the package list.", name))
            install(previous=app, release=release, automatic=args[0] == "auto")
        case _:
            raise ValueError(tr("Unknown operation"))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except (OSError, ValueError, KeyError, AttributeError, TypeError) as error:
        sys.exit(str(error))
