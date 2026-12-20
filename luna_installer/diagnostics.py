"""Read-only installation checks. Only known labels and parsed versions leave this module."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

from . import digest, read_json, tr
from . import boot
from .journal import Journal


# Keep these in sync with luna-bar, luna-lock and the three native builds.
COMMANDS = {
    "omarchy": "omarchy", "omarchy-shell": "omarchy", "omarchy-restart-hyprctl": "omarchy",
    "hyprctl": "hyprland", "qs": "quickshell", "bash": "bash", "python3": "python",
    "gcc": "gcc", "g++": "gcc", "pkg-config": "pkgconf", "cmake": "cmake",
    "wayland-scanner": "wayland", "jq": "jq", "flock": "util-linux", "awk": "gawk",
    "find": "findutils", "cmp": "diffutils", "sha256sum": "coreutils", "install": "coreutils",
}
MODULES = {
    "hyprland": "hyprland", "hyprgraphics": "hyprgraphics", "libdrm": "libdrm",
    "libinput": "libinput", "libudev": "systemd-libs", "libeis-1.0": "libei",
    "pixman-1": "pixman", "wayland-server": "wayland", "xkbcommon": "libxkbcommon",
    "gio-unix-2.0": "glib2", "lua": "lua", "wayland-client": "wayland",
    "wayland-protocols": "wayland-protocols", "Qt6Quick": "qt6-declarative",
    "Qt6Core": "qt6-base", "Qt6Widgets": "qt6-base", "Qt6Concurrent": "qt6-base",
    "Qt6DBus": "qt6-base", "Qt6Network": "qt6-base", "Qt6MultimediaWidgets": "qt6-multimedia",
    "Qt6PdfWidgets": "qt6-webengine", "libcrypto": "openssl", "libllhttp": "llhttp",
    "libtsm": "libtsm",
}
MINIMUM = {"Qt6Core": "6.8", "libcrypto": "3", "libtsm": "4.1"}
READ_ERRORS = (OSError, ValueError, RuntimeError, AttributeError, TypeError, KeyError)
VERSION = r"[0-9]{1,4}(?:\.[0-9]{1,4}){1,3}"
# Allow for native build output, staged payloads and rollback copies.
MIN_FREE_MIB = 512
HYPRLAND_HEADER = Path("/usr/include/hyprland/src/version.h")


def _query(*args):
    try:
        result = subprocess.run(args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL, timeout=2, encoding="utf-8",
                                errors="replace", env=dict(os.environ, LC_ALL="C"))
        if result.returncode == 0:
            return result.stdout.strip()
    except (OSError, subprocess.TimeoutExpired):
        pass
    return None


def _version(value):
    match = re.match(r"v?(" + VERSION + r")\b", value or "")
    return match[1] if match else ""


def _older(actual, minimum):
    def parts(value):
        return tuple(map(int, value.split("."))) + (0,) * (4 - value.count("."))
    return bool(actual) and parts(actual) < parts(minimum)


def _dependencies():
    missing = {name: package for name, package in COMMANDS.items() if not shutil.which(name)}
    if sys.version_info < (3, 11):
        missing["Python >= 3.11"] = "python"
    if not (shutil.which("make") or shutil.which("ninja")):
        missing["make / ninja"] = "make"
    if "cmake" not in missing:
        version = (_query("cmake", "--version") or "").removeprefix("cmake version ")
        if _older(_version(version), "3.21"):
            missing["CMake >= 3.21"] = "cmake"
    versions = {}
    if "pkg-config" not in missing:
        for name, package in MODULES.items():
            raw = _query("pkg-config", "--modversion", name)
            versions[name] = _version(raw)
            if raw is None or _older(versions[name], MINIMUM.get(name, "0")):
                label = f"{name} >= {MINIMUM[name]}" if name in MINIMUM else name
                missing[label] = package
        if versions.get("hyprland") and not HYPRLAND_HEADER.is_file():
            missing["hyprland/src/version.h"] = "hyprland"
        if versions.get("wayland-protocols"):
            directory = _query("pkg-config", "--variable=pkgdatadir", "wayland-protocols")
            for protocol in ("ext-foreign-toplevel-list", "ext-image-capture-source", "ext-image-copy-capture"):
                if directory and not (Path(directory) / "staging" / protocol / f"{protocol}-v1.xml").is_file():
                    missing[protocol] = "wayland-protocols"
    return missing, versions


def _repair(missing):
    packages = " ".join(sorted(set(missing.values())))
    return tr("Missing or outdated dependencies ({0}). Run {1}", ", ".join(missing),
              "sudo pacman -Syu " + packages)


def preflight(desktop):
    """Reject known build failures before the installer changes the desktop."""
    missing, versions = _dependencies()
    if missing:
        raise RuntimeError(_repair(missing))
    report = Report()
    _disk(report, desktop)
    _hyprland(report, versions.get("hyprland"), bool(os.getenv("XDG_RUNTIME_DIR")) or _live())
    errors = [item["name"] + " — " + item["detail"] for item in report.checks if item["status"] == "error"]
    if errors:
        raise RuntimeError("\n".join(errors))


class Report:
    def __init__(self):
        self.checks = []

    def add(self, name, detail, status="ok"):
        self.checks.append({"name": name, "status": status, "detail": detail})

    def check(self, name, valid, fix):
        self.add(name, tr("OK") if valid else fix, "ok" if valid else "error")

    def output(self, json_output):
        labels = {"ok": tr("OK"), "error": tr("Error"), "warn": tr("Warning"), "info": tr("Info")}
        lines = []
        for item in self.checks:
            line = f"[{labels[item['status']]}] {item['name']}"
            if item["detail"] != labels[item["status"]]:
                line += " — " + item["detail"]
            lines.append(line)
        text = "\n".join(lines)
        ok = all(item["status"] != "error" for item in self.checks)
        print(json.dumps({"text": text, "ok": ok, "checks": self.checks}, ensure_ascii=False)
              if json_output else text)
        return 0 if ok else 1


def _read(path):
    try:
        if path.is_file():
            return path.read_text(encoding="utf-8").strip()
    except READ_ERRORS:
        pass
    return ""


def _ipc(*args):
    try:
        return json.loads(_query(*args) or "null")
    except READ_ERRORS:
        return None


def _hyprctl(*args):
    instance = [] if os.getenv("HYPRLAND_INSTANCE_SIGNATURE") else ["--instance", "0"]
    return _ipc("hyprctl", *instance, "-j", *args)


def _live():
    return bool(os.getenv("HYPRLAND_INSTANCE_SIGNATURE") or
                (os.getenv("XDG_RUNTIME_DIR") and os.getenv("WAYLAND_DISPLAY")))


def _hyprland(report, headers, live):
    running = _hyprctl("version") if live else None
    if not isinstance(running, dict):
        running = {}
    runtime = _version(str(running.get("version"))) or _version(str(running.get("tag")))
    # The plugin API checks the commit even for builds with the same version.
    commit = str(running.get("commit"))
    if re.fullmatch("[a-f0-9]{40}", commit):
        compiled = re.search(r'^#define GIT_COMMIT_HASH\s+"([a-f0-9]{40})"', _read(HYPRLAND_HEADER), re.M)
        if compiled and compiled[1] != commit:
            report.add("Hyprland", tr("Hyprland build mismatch. Restart Hyprland and run ./luna install."), "error")
            return
    detail = tr("Headers {0} · running {1}", headers or tr("Unknown"), runtime or tr("Unknown"))
    if headers and runtime and runtime != headers:
        report.add("Hyprland", detail + ". " + tr("Restart Hyprland after updating, then run ./luna install."), "error")
    elif live and not runtime:
        report.add("Hyprland", detail + ". " + tr("Check hyprctl -j version in the running session."), "warn")
    else:
        report.add("Hyprland", detail, "ok" if headers and runtime else "info")


def _versions(report, desktop, versions, live):
    release = _read(desktop.source / "VERSION")
    if not re.fullmatch(VERSION + r"(?:-rc\.[0-9]+)?", release):
        release = tr("Unknown")
    report.add("Omarchy XP", release, "info")
    omarchy = _version(_query("omarchy-version"))
    if omarchy and omarchy.startswith("4."):
        report.add("Omarchy", omarchy)
    else:
        report.add("Omarchy", tr("{0} · Check compatibility with Omarchy 4.x.", omarchy or tr("Unknown")), "warn")

    _hyprland(report, versions.get("hyprland"), live)
    qt = versions.get("Qt6Core", "")
    report.add("Qt", qt or tr("Unknown"), "ok" if qt and not _older(qt, "6.8") else "warn")
    details = _query("qs", "--version", "-v") or _query("qs", "--version") or ""
    qs = re.search(r"(?m)^Quickshell:?\s+(" + VERSION + ")", details)
    built = re.search(r"(?m)^Qt: (" + VERSION + r") \(built against (" + VERSION + r")\)", details)
    report.add("Quickshell", qs[1] if qs else tr("Unknown"), "ok" if qs else "warn")
    if built and (built[1] != built[2] or qt and qt != built[1]):
        report.add("Quickshell", tr("Qt runtime {0}, build {1}. Update Qt and Quickshell together.",
                                    built[1], built[2]), "warn")
    if re.search(r"(?m)^\s*(?:Wayland|Session Lock|Hyprland IPC): OFF$", details):
        report.add("Quickshell", tr("Install the Omarchy build of Quickshell."), "error")


def _disk(report, desktop):
    target = desktop.state
    while not target.exists() and target != target.parent:
        target = target.parent
    free = shutil.disk_usage(target).free // (1024 ** 2)
    if free < MIN_FREE_MIB:
        report.add(tr("Disk space"), tr("Only {0} MiB available. Make at least {1} MiB available for the build and backups.",
                                      free, MIN_FREE_MIB), "error")
    else:
        report.add(tr("Disk space"), tr("{0} MiB available", free))
    if not target.is_dir() or not os.access(target, os.W_OK):
        report.add(tr("Disk space"), tr("Check write access to the Omarchy state directory."), "error")


def _backups(journal, info):
    if journal.shell.exists() and (not journal.shell.is_file() or not isinstance(read_json(journal.shell), dict)):
        return False
    for name in info["changes"]:
        before = info["original"].get(name)
        if before in (None, "dir"):
            continue
        saved = journal.backup / name
        if saved.parent.resolve() != saved.parent or digest(saved) != before:
            return False
    return True


def _records(report, desktop):
    journal = Journal(desktop.home)
    upgrade = Journal(desktop.home, upgrade=True)
    label = tr("Installation journal")
    try:
        info = journal.load()
        pending = upgrade.load()
        if not isinstance(info, dict) or not isinstance(pending, dict):
            raise ValueError
        if (journal.manifest.exists() and not info) or (upgrade.manifest.exists() and not pending):
            raise ValueError
        if info.get("phase") == "installed":
            if not isinstance(info.get("boot", {}), dict) or not all(
                    isinstance(info.get(key), dict) for key in ("original", "changes")):
                raise ValueError
        if pending and (not pending.get("transaction") or pending["transaction"] != info.get("transaction")):
            report.add(label, tr("Interrupted upgrade. Run ./luna install to recover."), "error")
        if info and info["phase"] != "installed":
            report.add(label, tr("Incomplete installation. Run ./luna install to recover."), "error")
            return {}
    except READ_ERRORS:
        report.add(label, tr("Invalid changes.json. Restore the installation journal from a trusted backup."), "error")
        return {}
    if not info:
        if desktop.plugin.exists() or desktop.hook.exists() or desktop.lock.exists():
            report.add(label, tr("Unmanaged Luna files. Check the original installation before upgrading."), "warn")
        else:
            report.add(label, tr("No managed Luna installation."), "info")
        report.add(tr("First backup"), tr("Not applicable"), "info")
        return {}
    release = str(info.get("version"))
    installed = tr("Installed")
    if re.fullmatch(VERSION + r"(?:-rc\.[0-9]+)?", release):
        installed += " " + release
    report.add(label, installed)
    try:
        valid = _backups(journal, info)
    except READ_ERRORS:
        valid = False
    report.check(tr("First backup"), valid, tr("Restore missing or damaged backups before uninstalling."))
    return info


def _boot(report, info):
    label = tr("Boot image")
    saved = info.get("boot", {})
    if not saved:
        if any(path.exists() or path.is_symlink() for path in boot.boot_files):
            report.add(label, tr("Check unmanaged boot files before installing."), "warn")
        elif not (boot.boot_rebuild.is_file() and shutil.which("sway") and shutil.which("seatd-launch")
                  and "/usr/lib/omarchy-splash/ui/" in _read(Path("/etc/initcpio/install/omarchy-splash"))):
            report.add(label, tr("Boot splash unavailable. Use ./luna install --desktop-only."), "info")
        else:
            report.add(label, tr("Optional boot splash is not installed."), "info")
        return
    intact = all(path.parent.resolve() == path.parent and path.is_file() and not path.is_symlink()
                 and digest(path) == saved.get(path.name) for path in boot.boot_files)
    report.check(label, intact and boot.boot_rebuild.is_file(),
                 tr("Check boot splash files and omarchy-update-boot-splash before rebuilding."))


def _configuration(report, desktop):
    config = Path(os.getenv("XDG_CONFIG_HOME") or desktop.home / ".config")
    shell = {}
    for path in (desktop.shell, config / "omarchy/luna-settings.json"):
        try:
            if not path.exists() and not path.is_symlink():
                report.add(path.name, tr("Using defaults"), "info")
                continue
            if not path.is_file():
                raise ValueError
            data = read_json(path)
            if not isinstance(data, dict):
                raise ValueError
            if path == desktop.shell:
                layout = data.get("bar", {}).get("layout", {})
                if not isinstance(layout, dict) or not all(isinstance(v, list) for v in layout.values()):
                    raise ValueError
                shell = data
            report.add(path.name, tr("OK"))
        except READ_ERRORS:
            report.add(path.name, tr("Check file permissions and JSON structure."), "error")
    return shell


def _taskbar(desktop, shell, active, live):
    if read_json(desktop.plugin / "manifest.json").get("id") != desktop.plugin.name:
        return False
    if not all((desktop.plugin / name).is_file() for name in ("BarWidget.qml", "capture/liblunacapture.so")):
        return False
    if not active:
        return True
    if shell.get(desktop.plugin.name, {}).get("layoutVersion") != 4:
        return False
    bar = shell.get("bar", {})
    widgets = (widget for section in bar.get("layout", {}).values() for widget in section)
    primary = any(isinstance(item, dict) and item.get("id") == desktop.plugin.name
                  and item.get("taskbar") for item in widgets)
    if not live or not primary or bar.get("position") in ("left", "right"):
        return True
    return _query("omarchy-shell", desktop.plugin.name, "ping") == "ok"


def _lock(desktop, live):
    manifest = read_json(desktop.lock / "manifest.json")
    if manifest.get("id") != desktop.lock.name or manifest.get("omarchy", {}).get("clonedFrom") != "omarchy.lock":
        return False
    if not all((desktop.lock / name).is_file() for name in ("Service.qml", "Luna.qml")):
        return False
    if not live:
        return True
    plugins = _ipc("omarchy-shell", "shell", "listPlugins")
    enabled = isinstance(plugins, list) and any(isinstance(item, dict) and item.get("id") == desktop.lock.name
                                                and item.get("enabled") for item in plugins)
    return enabled and _query("omarchy-shell", "lock", "status") is not None


def _frame(desktop, active, live, headers):
    directory = desktop.state / "luna-frame"
    name = _read(directory / "current")
    if not name.startswith("luna-") or "/" in name or not name.endswith(".so") or not (directory / name).is_file():
        return False
    if headers and not name.startswith(f"luna-{headers}-"):
        return False
    if not active:
        return True
    if not desktop.toggle.is_file() or digest(desktop.toggle) != digest(desktop.plugin / "luna.lua"):
        return False
    if not live:
        return True
    plugins = _hyprctl("plugin", "list")
    return isinstance(plugins, list) and any(isinstance(item, dict) and item.get("name") == "luna-frame"
                                             and item.get("version") == "1.7" for item in plugins)


def _desktop(report, desktop, info, live, headers):
    shell = _configuration(report, desktop)
    current = _read(desktop.state / "current/theme.name")
    active = current == desktop.theme.name
    if active:
        report.add(tr("Theme"), "omarchy-xp")
    elif current:
        report.add(tr("Theme"), tr("Another theme is active."), "info")
    else:
        report.add(tr("Theme"), tr("Unknown"), "warn")
    if not info and not active and not desktop.plugin.exists() and not desktop.lock.exists():
        for label in (tr("Taskbar"), tr("Lock screen"), tr("Window plugin"), tr("File manager")):
            report.add(label, tr("Not applicable"), "info")
        return
    files = desktop.state / "luna-files/luna-files"
    checks = (
        (tr("Theme hook"), lambda: desktop.hook.is_file() and (desktop.theme / "luna").is_file()),
        (tr("Taskbar"), lambda: _taskbar(desktop, shell, active, live)),
        (tr("Lock screen"), lambda: _lock(desktop, live)),
        (tr("Window plugin"), lambda: _frame(desktop, active, live, headers)),
        (tr("File manager"), lambda: files.is_file() and os.access(files, os.X_OK)),
    )
    for label, probe in checks:
        try:
            valid = probe()
        except READ_ERRORS:
            valid = False
        report.check(label, valid, tr("Check local changes, then run ./luna install from an unlocked session."))


def doctor(desktop, *, json_output=False):
    report = Report()
    live = _live()
    missing, versions = _dependencies()
    _versions(report, desktop, versions, live)
    report.check(tr("Dependencies"), not missing, _repair(missing) if missing else "")
    try:
        _disk(report, desktop)
    except READ_ERRORS:
        report.add(tr("Disk space"), tr("Check write access to the Omarchy state directory."), "warn")
    if live:
        report.check("Omarchy Shell", _query("omarchy-shell", "shell", "ping") == "ok",
                     tr("Check the running Omarchy Shell session."))
    else:
        report.add("Omarchy Shell", tr("Offline. Run ./luna doctor in Omarchy to check live services."), "info")
    info = _records(report, desktop)
    _desktop(report, desktop, info, live, versions.get("hyprland"))
    try:
        _boot(report, info)
    except READ_ERRORS:
        report.add(tr("Boot image"), tr("Check boot splash files and omarchy-update-boot-splash before rebuilding."), "error")
    return report.output(json_output)
