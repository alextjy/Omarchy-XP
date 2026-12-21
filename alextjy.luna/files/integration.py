"""Register Explorer file handlers and the file chooser for the duration of a Luna session."""
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

plugin = Path(__file__).resolve().parent
sys.path.insert(0, str(plugin.parent))
from luna_i18n import tr

program = Path.home() / ".local/state/omarchy/luna-files/luna-files"
config = Path(os.getenv("XDG_CONFIG_HOME") or Path.home() / ".config")
data = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
state = Path(os.getenv("XDG_STATE_HOME") or Path.home() / ".local/state")
record = state / "omarchy/luna-file-associations.json"
entry = data / "applications/luna-files.desktop"
service = data / "dbus-1/services/org.freedesktop.FileManager1.service"
chooser_name = "org.freedesktop.impl.portal.desktop.luna"
chooser_interface = b"org.freedesktop.impl.portal.FileChooser"
chooser_service = service.with_name(chooser_name + ".service")
descriptor = data / "xdg-desktop-portal/portals/luna.portal"
portal_config = config / "xdg-desktop-portal/hyprland-portals.conf"
portal_record = record.with_name("luna-file-chooser.json")
desktop_id = entry.name.encode()
defaults = b"[Default Applications]"
created = b"# Luna Explorer temporary defaults"
owned = b"X-Luna-Managed=true"
preference = re.compile(rb"^[ \t]*([^ \t=]+)[ \t]*=[ \t]*(.*)$")


def read(path):
    try:
        return path.read_bytes()
    except FileNotFoundError:
        return b""


def write(path, content, *, keep_empty=False):
    if path.is_symlink():
        raise OSError(tr("Refusing to replace a symbolic link at {0}", path))
    if content == read(path) and (path.exists() or not keep_empty):
        return
    if not content and not keep_empty:
        path.unlink(missing_ok=True)
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        try:
            tmp.write(content)
            tmp.flush()
            if path not in (record, portal_record):
                os.fchmod(tmp.fileno(), path.stat().st_mode & 0o777 if path.exists() else 0o644)
            os.replace(tmp.name, path)
        finally:
            Path(tmp.name).unlink(missing_ok=True)


def desktop_entry():
    # xdg-mime looks up the literal first word of Exec with command -v.
    exe = str(program)
    if not re.fullmatch(r"[\w./+-]+", exe):
        escaped = re.sub(r'(["$`\\])', r'\\\1', exe)
        escaped = escaped.replace("\\", "\\\\").replace("%", "%%")
        exe = f'/usr/bin/env "{escaped}"'
    icon = str(plugin / "art/computer.png").replace("\\", "\\\\")
    return (plugin / entry.name).read_text().replace(
        "Exec=luna-files", f"Exec={exe}"
    ).replace("Icon=luna-files", f"Icon={icon}").encode()


def file_manager_service(active):
    if service.is_symlink() or (service.exists() and owned not in read(service).splitlines()):
        return
    if not active:
        write(service, b"")
        return
    content = ("[D-BUS Service]\nName=org.freedesktop.FileManager1\n"
               f"Exec={shlex.quote(str(program))} --service\nX-Luna-Managed=true\n")
    write(service, content.encode())


def inherited_portals():
    # xdg-desktop-portal reads only the first matching file. A new Hyprland
    # override must carry forward the other backends from that file.
    configs = (os.getenv("XDG_CONFIG_DIRS") or "/etc/xdg").split(":")
    shares = (os.getenv("XDG_DATA_DIRS") or "/usr/local/share:/usr/share").split(":")
    for root in (config, *configs, "/etc", data, *shares, "/usr/share"):
        if not Path(root).is_absolute():
            continue
        for name in (portal_config.name, "portals.conf"):
            path = Path(root) / "xdg-desktop-portal" / name
            if path.is_file():
                return path.read_bytes()
    return b"[preferred]\ndefault=hyprland;gtk\n"


def chooser_preference(content, *, remove=False, inserted=False):
    lines = content.splitlines(keepends=True)
    section = row = None
    preferred = False
    for index, line in enumerate(lines):
        if line.lstrip().startswith(b"["):
            preferred = line.strip() == b"[preferred]"
            if preferred:
                section = index
        elif preferred and (match := preference.match(line.rstrip(b"\r\n"))):
            if match[1] == chooser_interface:
                row = index, match
    if row:
        index, match = row
        value = match[2]
        backends = value.split(b";")
        if remove:
            backends = [backend for backend in backends if backend.strip() != b"luna"]
            if inserted and not any(backends):
                lines[index] = b""
            else:
                lines[index] = lines[index][:match.start(2)] + b";".join(backends) + lines[index][match.end(2):]
        elif b"luna" not in (backend.strip() for backend in backends):
            lines[index] = lines[index][:match.start(2)] + b"luna;" + lines[index][match.start(2):]
    elif not remove:
        ending = b"\r\n" if b"\r\n" in content else b"\n"
        if section is None:
            lines.insert(0, b"[preferred]" + ending)
            section = 0
        if not lines[section].endswith(b"\n"):
            lines[section] += ending
        lines.insert(section + 1, chooser_interface + b"=luna" + ending)
    return b"".join(lines), row is None


def reload_portals():
    runtime = os.getenv("XDG_RUNTIME_DIR")
    if not runtime or not (Path(runtime) / "systemd/private").exists():
        return
    # The portal reads its implementation list only at startup. Do not
    # start a previously inactive service or bounce it on each theme tint.
    for command in (["busctl", "--user", "call", "org.freedesktop.DBus", "/org/freedesktop/DBus",
                     "org.freedesktop.DBus", "ReloadConfig"],
                    ["systemctl", "--user", "try-restart", "xdg-desktop-portal.service"]):
        try:
            subprocess.run(command, check=True, timeout=30)
        except subprocess.SubprocessError as error:
            raise OSError(str(error)) from error


def restore_chooser(saved):
    if portal_config.resolve() == portal_config and (not portal_config.exists() or portal_config.is_file()):
        current = read(portal_config)
        expected = bytes.fromhex(saved["configured"])
        if current == expected:
            write(portal_config, bytes.fromhex(saved["original"]), keep_empty=saved["existed"])
        elif saved["added"] and b"luna" in current:
            content, _ = chooser_preference(current, remove=True, inserted=saved["inserted"])
            write(portal_config, content, keep_empty=saved["existed"])
    for path, key in ((descriptor, "descriptor"), (chooser_service, "service")):
        if path.resolve() == path and path.is_file() and read(path) == bytes.fromhex(saved[key]):
            write(path, b"")
    reload_portals()
    portal_record.unlink()


def file_chooser(active):
    if portal_record.resolve() != portal_record:
        raise OSError(tr("Unexpected link at {0}", portal_record))
    if portal_record.exists():
        saved = json.loads(portal_record.read_text())
        if active and saved["applied"]:
            return False
        # Interrupted activation or deactivation. Preserve the original
        # snapshot until all three files and the live service agree.
        saved["applied"] = False
        write(portal_record, json.dumps(saved).encode())
        restore_chooser(saved)
    if not active:
        return False
    for path in (chooser_service, descriptor, portal_config):
        if path.resolve() != path or (path.exists() and (path != portal_config or not path.is_file())):
            print(tr("File chooser registration already in use at {0}", path), file=sys.stderr)
            return False
    original = read(portal_config)
    baseline = original if portal_config.exists() else inherited_portals()
    configured, inserted = chooser_preference(baseline)
    activation = (f"[D-BUS Service]\nName={chooser_name}\n"
                  f"Exec={shlex.quote(str(program))} --file-chooser\nX-Luna-Managed=true\n").encode()
    backend = (f"[portal]\nDBusName={chooser_name}\nInterfaces={chooser_interface.decode()};\n"
               "X-Luna-Managed=true\n").encode()
    saved = dict(original=original.hex(), existed=portal_config.exists(), configured=configured.hex(),
                 inserted=inserted, added=configured != baseline, service=activation.hex(),
                 descriptor=backend.hex(), applied=False)
    write(portal_record, json.dumps(saved).encode())
    try:
        write(chooser_service, activation)
        write(descriptor, backend)
        write(portal_config, configured)
        reload_portals()
        saved["applied"] = True
        write(portal_record, json.dumps(saved).encode())
    except OSError:
        restore_chooser(saved)
        raise
    return True


def mime_types(launcher):
    for line in launcher.splitlines():
        if line.startswith(b"MimeType="):
            return line.removeprefix(b"MimeType=").rstrip(b";").split(b";")
    return []


def preferences(lines):
    section = None
    rows = {}
    for index, line in enumerate(lines):
        if line.lstrip().startswith(b"["):
            if line.strip() == defaults:
                section = index
            elif section is not None:
                break
        elif section is not None and (match := preference.match(line.rstrip(b"\r\n"))):
            rows.setdefault(match[1], (index, match))
    return section, rows


def has_luna(value):
    return any(item.strip() == desktop_id for item in value.split(b";"))


def update(content, active, types):
    # Prepend just our desktop id. The original fallback list, including
    # formatting and any edits made while Luna was active, stays in place.
    lines = content.splitlines(keepends=True)
    section, rows = preferences(lines)
    missing = []
    for mime in types:
        if mime not in rows:
            missing.append(mime)
            continue
        index, match = rows[mime]
        line = lines[index]
        value = match[2]
        if active:
            if has_luna(value):
                continue
            updated = desktop_id + b";" + value
        else:
            updated = b";".join(item for item in value.split(b";") if item.strip() != desktop_id)
        if updated != value:
            lines[index] = line[:match.start(2)] + updated + line[match.end(2):] if updated else b""
    if active and missing:
        ending = b"\r\n" if section is not None and lines[section].endswith(b"\r\n") else b"\n"
        additions = [mime + b"=" + desktop_id + b";" + ending for mime in missing]
        if section is None:
            return created + b"\n" + defaults + b"\n" + b"".join(additions) + content
        if not lines[section].endswith(b"\n"):
            lines[section] += ending
        lines[section + 1:section + 1] = additions
    result = b"".join(lines)
    header = created + b"\n" + defaults + b"\n"
    if not active and result.startswith(header):
        rest = result[len(header):]
        if not re.search(rb"(?m)^[^#\s\[].*=", rest.split(b"[", 1)[0]):
            return rest
        return result[len(created) + 1:]
    return result


def associations(active, types, previous):
    generic = config / "mimeapps.list"
    hypr = config / "hyprland-mimeapps.list"
    if record.is_symlink():
        raise OSError(tr("Unexpected link at {0}", record))
    if not record.exists() and owned in previous.splitlines():
        # Releases before archive support prepended a directory association
        # without a journal. Retire it before taking the first snapshot.
        for path in (hypr, generic):
            content = read(path)
            if desktop_id in content and not path.is_symlink():
                write(path, update(content, False, [b"inode/directory"]))

    if record.exists():
        saved = json.loads(record.read_text())
        target = hypr if saved["hypr"] else generic
        original = bytes.fromhex(saved["original"])
        managed = [mime.encode() for mime in saved["types"]]
        content = read(target)
        if not active:
            # Restore byte-for-byte when possible. Otherwise remove only our
            # additions from the user's latest preferences.
            if content == update(original, True, managed):
                write(target, original, keep_empty=saved["existed"])
            elif desktop_id in content or content.startswith(created):
                write(target, update(content, False, managed))
            record.unlink()
            return
        # Upgrades can introduce new file types. Reapply only the new
        # associations, even when a user has replaced an earlier default.
        if saved.get("applied"):
            known = set(mime_types(previous)) | set(managed)
            _, rows = preferences(content.splitlines())
            added = [mime for mime in types if mime not in known
                     and (mime not in rows or not has_luna(rows[mime][1][2]))]
            if not added:
                return
            prior = record.read_bytes()
            saved["types"].extend(mime.decode() for mime in added)
            write(record, json.dumps(saved).encode())
            try:
                before = update(original, True, managed)
                amended = update(original, True, managed + added) if content == before else update(content, True, added)
                write(target, amended)
            except OSError:
                write(record, prior)
                raise
            return
    elif active:
        # A desktop-specific association wins over the generic one.
        _, overrides = preferences(read(hypr).splitlines())
        target = hypr if generic.is_symlink() or overrides.keys() & set(types) else generic
        if target.is_symlink():
            raise OSError(tr("Refusing to replace a symbolic link at {0}", target))
        content = read(target)
        _, rows = preferences(content.splitlines())
        existing = {mime for mime, (_, match) in rows.items() if has_luna(match[2])}
        managed = [mime for mime in types if mime not in existing]
        saved = dict(hypr=target == hypr, existed=target.exists(), original=content.hex(),
                     types=[mime.decode() for mime in managed])
        write(record, json.dumps(saved).encode())
    else:
        return
    try:
        write(target, update(content, True, managed))
        saved["applied"] = True
        write(record, json.dumps(saved).encode())
    except OSError:
        if read(target) == update(content, True, managed):
            write(target, content, keep_empty=saved["existed"])
        record.unlink()
        raise


def switch(active):
    previous = read(entry)
    launcher = desktop_entry()
    types = mime_types(launcher)
    if active:
        if entry.exists() and owned not in previous.splitlines():
            raise OSError(tr("Unexpected desktop entry at {0}", entry))
        if not os.access(program, os.X_OK):
            raise OSError(tr("Missing executable at {0}", program))
        activated = file_chooser(True)
        try:
            write(entry, launcher)
            associations(True, types, previous)
        except OSError:
            if activated:
                file_chooser(False)
            write(entry, previous)
            raise
    else:
        file_chooser(False)
        associations(False, types, previous)
        if owned in previous.splitlines():
            write(entry, b"")
    try:
        file_manager_service(active)
    except OSError as error:
        print(tr("My Computer FileManager1: {0}", error), file=sys.stderr)
    if active and (os.getenv("WAYLAND_DISPLAY") or os.getenv("DISPLAY")):
        subprocess.Popen([program, "--background"], start_new_session=True, stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


if __name__ == "__main__":
    if sys.argv[1:] not in (["on"], ["off"], ["chooser-off"]):
        sys.exit(tr("Usage: integration.py on|off"))
    try:
        if sys.argv[1] == "chooser-off":
            file_chooser(False)
        else:
            switch(sys.argv[1] == "on")
    except OSError as error:
        sys.exit(tr("My Computer: {0}", error))
