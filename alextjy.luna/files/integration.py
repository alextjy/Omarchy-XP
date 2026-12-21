"""Register Explorer file handlers and the file chooser for the duration of a Luna session."""
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

plugin = Path(__file__).resolve().parent
sys.path.insert(0, str(plugin.parent))
from luna_i18n import tr
from luna_state import atomic_write, record_is_current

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
chooser_files = ((descriptor, "descriptor"), (chooser_service, "service"))
portal_config = config / "xdg-desktop-portal/hyprland-portals.conf"
portal_record = record.with_name("luna-file-chooser.json")
generic = config / "mimeapps.list"
hypr = config / "hyprland-mimeapps.list"
desktop_id = entry.name.encode()
defaults = b"[Default Applications]"
created = b"# Luna Explorer temporary defaults"
owned = b"X-Luna-Managed=true"
inactive = b"X-Luna-Managed=false"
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
    mode = None
    if path not in (record, portal_record):
        mode = path.stat().st_mode & 0o777 if path.exists() else 0o644
    atomic_write(path, content, mode=mode)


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
    content = ("[D-BUS Service]\nName=org.freedesktop.FileManager1\n"
               f"Exec={shlex.quote(str(program))} --service\nX-Luna-Managed=true\n").encode()
    if service.is_symlink() or (service.exists() and read(service) != content):
        return
    write(service, content if active else b"")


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


def matches_registration(path, expected):
    return path.resolve() == path and path.is_file() and read(path) == bytes.fromhex(expected)


def chooser_phase(saved):
    if saved.get("restoring"):
        return "restoring"
    if saved["applied"]:
        return "active"
    if not all(matches_registration(path, saved[key]) for path, key in chooser_files):
        return "registering"
    # Preferences are published last. After that, a new backend picked
    # while the portal was reloading must win over the recorded choice.
    if portal_config.resolve() != portal_config or not portal_config.is_file():
        return "registering"
    if saved["configured"] != saved["original"] and read(portal_config) == bytes.fromhex(saved["original"]):
        return "registering"
    return "reloading"


def reload_chooser():
    # Installer rollback can run chooser-off while the theme hook waits for
    # systemd. Only the registration that requested this reload can finish it.
    with portal_record.open("rb") as pending:
        try:
            reload_portals()
        except OSError:
            if record_is_current(pending):
                raise
            return False
        return record_is_current(pending)


def restore_chooser(saved):
    # Both cancellation and a failed first reload can interrupt cleanup.
    saved.update(applied=False, restoring=True)
    write(portal_record, json.dumps(saved).encode())
    if portal_config.resolve() == portal_config and (not portal_config.exists() or portal_config.is_file()):
        current = read(portal_config)
        expected = bytes.fromhex(saved["configured"])
        if current == expected:
            write(portal_config, bytes.fromhex(saved["original"]), keep_empty=saved["existed"])
        elif saved["added"] and b"luna" in current:
            content, _ = chooser_preference(current, remove=True, inserted=saved["inserted"])
            write(portal_config, content, keep_empty=saved["existed"])
    for path, key in chooser_files:
        if matches_registration(path, saved[key]):
            write(path, b"")
    if not reload_chooser():
        return False
    portal_record.unlink()
    return True


def finish_chooser(saved):
    if not reload_chooser():
        return False
    saved["applied"] = True
    write(portal_record, json.dumps(saved).encode())
    return True


def file_chooser(active):
    if portal_record.resolve() != portal_record:
        raise OSError(tr("Unexpected link at {0}", portal_record))
    if portal_record.exists():
        saved = json.loads(portal_record.read_text())
        if active:
            phase = chooser_phase(saved)
            if phase == "active":
                return False
            if phase == "reloading":
                return finish_chooser(saved)
        if not restore_chooser(saved):
            return False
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
        return finish_chooser(saved)
    except OSError:
        restore_chooser(saved)
        raise


def mime_types(launcher):
    for line in launcher.splitlines():
        if line.startswith(b"MimeType="):
            return line.removeprefix(b"MimeType=").rstrip(b";").split(b";")
    return []


def launcher_state(launcher, saved):
    if entry.is_symlink():
        return "linked", b""
    if not entry.exists():
        return "absent", b""
    previous = entry.read_bytes()
    if previous == launcher:
        return "stock", previous
    lines = previous.splitlines()
    if owned in lines:
        if not saved and mime_types(previous) == [b"inode/directory"]:
            return "legacy", previous
        return "custom", previous
    return ("inactive" if inactive in lines else "foreign"), previous


def launcher_content(owner, previous, launcher, saved):
    if owner in ("absent", "stock", "legacy"):
        return launcher
    if owner == "linked":
        raise OSError(tr("Refusing to replace a symbolic link at {0}", entry))
    if owner == "foreign":
        raise OSError(tr("Unexpected desktop entry at {0}", entry))
    if owner == "inactive":
        # An explicit opt-out during an active session takes precedence.
        enabled = re.sub(rb"(?m)^" + inactive + rb"(?=\r?$)", owned, previous)
        if saved or enabled == launcher:
            return previous
        command = next(line for line in launcher.splitlines() if line.startswith(b"Exec="))
        if command not in previous.splitlines():
            raise OSError(tr("Unexpected desktop entry at {0}", entry))
        return enabled
    if saved:
        # A new release may extend MimeType. Don't mistake a user's removal
        # of an already managed type for an older version of the launcher.
        types = mime_types(launcher)
        added = set(types) - set(mime_types(previous))
        if added and added.isdisjoint(known_types(saved)):
            old_types = b";".join(mime for mime in types if mime not in added) + b";"
            if previous == re.sub(rb"(?m)^MimeType=.*$", b"MimeType=" + old_types, launcher):
                return launcher
    return previous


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


def defaults_by_type(content):
    _, rows = preferences(content.splitlines())
    return {mime: match[2] for mime, (_, match) in rows.items()}


def known_types(saved):
    # A failed upgrade can roll the launcher back before a retry. Only
    # completed registrations count as existing formats in that case.
    pending = saved.get("pending", {}).get("types", [])
    known = set(saved["types"]) - set(pending)
    known.update(saved.get("unmanaged", []))
    original = defaults_by_type(bytes.fromhex(saved["original"]))
    return {mime.encode() for mime in known} | {mime for mime, value in original.items() if has_luna(value)}


def pending_types(before, content, types):
    # All defaults are replaced together. A surviving Luna value shows the
    # write already happened, including when another row was deleted later.
    if before == content:
        return types
    now = defaults_by_type(content)
    if any(has_luna(now.get(mime, b"")) for mime in types):
        return []
    prior = defaults_by_type(before)
    return [mime for mime in types if prior.get(mime) == now.get(mime)]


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
        _, remaining = preferences(result.splitlines())
        if not remaining:
            return rest
        return result[len(created) + 1:]
    return result


def retire_legacy_defaults():
    # The directory-only launcher is the sole ownership record. Retire the
    # defaults while it is still present so interruption is retryable.
    for path in (hypr, generic):
        if path.is_symlink():
            continue
        content = read(path)
        if desktop_id in content:
            write(path, update(content, False, [b"inode/directory"]))


def association_phase(saved):
    if saved is None:
        return "inactive"
    if "pending" in saved:
        return "upgrading"
    return "active" if saved.get("applied") else "activating"


def stage_upgrade(saved, content, types):
    # The desktop entry may already be from the new version after a crash.
    # Consult the journal and the original choices, not the published entry.
    known = known_types(saved)
    new = [mime for mime in types if mime not in known]
    if not new:
        return
    current = defaults_by_type(content)
    added = [mime for mime in new if not has_luna(current.get(mime, b""))]
    saved.setdefault("unmanaged", []).extend(mime.decode() for mime in new if mime not in added)
    if added:
        saved["pending"] = dict(before=content.hex(), types=[mime.decode() for mime in added])
        saved["types"].extend(saved["pending"]["types"])
    write(record, json.dumps(saved).encode())


def finish_upgrade(saved, target, original, content):
    pending = saved.pop("pending")
    added = [mime.encode() for mime in pending["types"]]
    remaining = pending_types(bytes.fromhex(pending["before"]), content, added)
    all_types = [mime.encode() for mime in saved["types"]]
    if remaining == added and content == update(original, True, all_types[:-len(added)]):
        write(target, update(original, True, all_types))
    elif remaining:
        write(target, update(content, True, remaining))
    write(record, json.dumps(saved).encode())


def associations(active, types, saved):
    phase = association_phase(saved)
    if phase != "inactive":
        target = hypr if saved["hypr"] else generic
        original = bytes.fromhex(saved["original"])
        managed = [mime.encode() for mime in saved["types"]]
        if not active and target.is_symlink():
            record.unlink()
            return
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
        if phase != "activating":
            if phase == "active":
                stage_upgrade(saved, content, types)
            if association_phase(saved) == "upgrading":
                finish_upgrade(saved, target, original, content)
            return
        managed = pending_types(original, content, managed)
    elif active:
        # A desktop-specific association wins over the generic one.
        _, overrides = preferences(read(hypr).splitlines())
        target = hypr if generic.is_symlink() or overrides.keys() & set(types) else generic
        if target.is_symlink():
            raise OSError(tr("Refusing to replace a symbolic link at {0}", target))
        content = read(target)
        current = defaults_by_type(content)
        managed = [mime for mime in types if not has_luna(current.get(mime, b""))]
        saved = dict(hypr=target == hypr, existed=target.exists(), original=content.hex(),
                     types=[mime.decode() for mime in managed])
        write(record, json.dumps(saved).encode())
    else:
        return
    if not managed:
        saved["applied"] = True
        write(record, json.dumps(saved).encode())
        return
    applied = update(content, True, managed)
    try:
        write(target, applied)
        saved["applied"] = True
        write(record, json.dumps(saved).encode())
    except OSError:
        if read(target) == applied:
            write(target, content, keep_empty=saved["existed"])
        record.unlink()
        raise


def switch(active):
    if record.is_symlink():
        raise OSError(tr("Unexpected link at {0}", record))
    saved = json.loads(record.read_text()) if record.exists() else None
    launcher = desktop_entry()
    types = mime_types(launcher)
    if active:
        owner, previous = launcher_state(launcher, saved)
        content = launcher_content(owner, previous, launcher, saved)
        if not os.access(program, os.X_OK):
            raise OSError(tr("Missing executable at {0}", program))
        activated = file_chooser(True)
        try:
            if launcher_state(launcher, saved) != (owner, previous):
                raise OSError(tr("Unexpected desktop entry at {0}", entry))
            if owner == "legacy":
                retire_legacy_defaults()
            write(entry, content)
            associations(True, types, saved)
        except OSError:
            if activated:
                file_chooser(False)
            if not entry.is_symlink() and read(entry) == content:
                write(entry, previous)
            raise
    else:
        # A portal restart can block while the user edits the launcher.
        file_chooser(False)
        associations(False, types, saved)
        owner, previous = launcher_state(launcher, saved)
        if owner == "legacy":
            retire_legacy_defaults()
        if owner in ("stock", "legacy"):
            write(entry, b"")
        elif owner == "custom":
            # The background receiver follows this marker even on a customized entry.
            write(entry, re.sub(rb"(?m)^" + owned + rb"(?=\r?$)", inactive, previous))
    try:
        file_manager_service(active)
    except OSError as error:
        if not active:
            raise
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
