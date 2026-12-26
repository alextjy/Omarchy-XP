"""Offscreen renderer used by previews and by untrusted custom widgets."""
import json
from pathlib import Path
import resource
import subprocess
import tempfile

from . import tr, write_json
from .widget_data import decode_value, lunar_month
from .widget_packages import LIBRARY, PLUGIN, STYLES, require, size
from luna_i18n import language


def limits():
    resource.setrlimit(resource.RLIMIT_FSIZE, (16 << 20, 16 << 20))
    resource.setrlimit(resource.RLIMIT_CPU, (5, 6))
    resource.setrlimit(resource.RLIMIT_NOFILE, (128, 128))


def sandbox(work, package, command, stdin="", timeout=10):
    args = ["bwrap", "--die-with-parent", "--new-session", "--unshare-all", "--clearenv",
            "--ro-bind", "/usr", "/usr", "--symlink", "usr/lib", "/lib",
            "--symlink", "usr/lib", "/lib64", "--symlink", "usr/bin", "/bin",
            "--ro-bind", "/etc/fonts", "/etc/fonts", "--ro-bind-try", "/etc/localtime", "/etc/localtime",
            "--proc", "/proc", "--dev", "/dev",
            "--tmpfs", "/tmp", "--dir", "/tmp/home", "--dir", "/tmp/run",
            "--setenv", "HOME", "/tmp/home", "--setenv", "XDG_RUNTIME_DIR", "/tmp/run",
            "--setenv", "QT_QPA_PLATFORM", "offscreen", "--setenv", "QT_QUICK_BACKEND", "software",
            "--setenv", "QML_XHR_ALLOW_FILE_READ", "1", "--setenv", "QT_FORCE_STDERR_LOGGING", "1",
            "--setenv", "LANG", "C.UTF-8", "--setenv", "PATH", "/usr/bin",
            "--ro-bind", PLUGIN.parent / "k1/qml", "/k1/qml",
            "--ro-bind", PLUGIN.parent / "k1/fonts", "/k1/fonts",
            "--ro-bind", PLUGIN.parent / "k1/controls", "/k1/controls",
            "--ro-bind", PLUGIN.parent / "k1/icons", "/k1/icons",
            "--setenv", "FONTCONFIG_FILE", "/k1/fonts/fonts.conf",
            "--ro-bind", LIBRARY, "/sdk/widgets", "--ro-bind", PLUGIN / "ResourceStats.js", "/sdk/ResourceStats.js",
            "--bind", work, "/work", "--chdir", "/work"]
    if package:
        args.extend(["--ro-bind", package.absolute(), "/package"])
    with tempfile.TemporaryFile() as log:
        try:
            result = subprocess.run([*args, "--", *command], input=stdin.encode(), stdout=log, stderr=log,
                                    timeout=timeout, preexec_fn=limits)
        except subprocess.TimeoutExpired:
            raise ValueError(tr("Widget preview or data request timed out.")) from None
        log.seek(0)
        message = log.read(131072).decode(errors="replace").strip()
    if result.returncode:
        raise ValueError(tr("Widget process failed: {0}", message[:1600]))
    return message


def render(spec, folder, options, dimensions, style, code, *, data=None, sources=None, preview=True):
    require(size(dimensions, spec["minimumSize"]), "size")
    require(style in STYLES, "style")
    if spec["template"] == "custom":
        spec = dict(spec, source="file:///package/Widget.qml", isolated=False,
                    checkSettings=(folder / "Settings.qml").is_file())
    translations = {}
    for locale in dict.fromkeys(("en", code)):
        catalog = PLUGIN / "i18n" / (locale + ".json")
        if not catalog.is_file():
            continue
        labels = json.loads(catalog.read_text())
        translations.update({k: v for k, v in labels.items() if k.startswith(("widget.", "resource."))})
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        # Load as data, never interpolate user text into the QML program.
        write_json(work / "input.json", {"spec": spec, "options": options, "size": dimensions, "style": style,
                   "language": code, "labels": translations, "data": data or {},
                   "sources": sources or {}, "preview": preview})
        log = sandbox(work, folder, ["/usr/lib/qt6/bin/qml", "--transparent", "/sdk/widgets/Preview.qml"])
        png = work / "image.png"
        if (not png.is_file() or png.is_symlink() or png.stat().st_size > 16 << 20 or
                any(s in log for s in ("Error:", "Unable to assign", "Binding loop", "Cannot assign",
                                       "is not a function", "is not a type", "is not installed"))):
            raise ValueError(tr("Widget process failed: {0}", log[:1600]))
        image = png.read_bytes()
        require(image[:8] == b"\x89PNG\r\n\x1a\n" and
                [int.from_bytes(image[i:i+4], "big") for i in (16, 20)] == dimensions, "PNG")
        return image


def preview_sources(spec, samples):
    names = [*spec.get("sources", []), *spec.get("localFiles", []), *spec.get("feeds", {})]
    values = {
        "system": {"cpu": 36, "memory": 58, "temperature": 48, "swap": 2, "disk": 46,
                   "read": 942000, "write": 135000},
        "gpu": {"gpu": 18, "gpuTemperature": 42},
        "network": {"adapter": "eth0", "upload": 620000, "download": 1250000},
        "battery": {"percentage": 72, "onBattery": True, "timeToEmpty": 10800, "timeToFull": 0},
        "media": {"trackTitle": "Luna", "trackArtist": "Omarchy", "identity": "Player", "isPlaying": True},
        "updates": {"count": 3, "checkedAt": 1700000000000},
    }
    if samples:
        with samples.open("rb") as stream:
            supplied = decode_value(stream.read(65537))
        require(isinstance(supplied, dict) and supplied.keys() <= set(names), "samples")
        values.update(supplied)
    return {key: {"value": values[key]} if values.get(key) is not None else {"unavailable": True}
            for key in names}


def verify(spec, folder):
    preview(spec, folder, spec.get("options", {}))


def preview(spec, folder, options, args=None):
    sources = preview_sources(spec, getattr(args, "samples", None))
    data = payload(spec, folder, options, sources)
    if spec["template"] == "calendar":
        from datetime import date
        data = lunar_month(date.today().strftime("%Y-%m"))
    return render(spec, folder, options, getattr(args, "size", None) or spec["defaultSize"],
                  getattr(args, "style", None) or spec.get("style", "classic"),
                  getattr(args, "language", None) or language(), data=data, sources=sources)


def payload(spec, folder, options, sources):
    if not spec.get("provider"):
        return sources.get("feed", {})
    inputs = {"options": options, "sources": sources} if spec.get("providerInput") == "sources" else options
    with tempfile.TemporaryDirectory() as tmp:
        message = sandbox(Path(tmp), folder, ["/usr/bin/python3", "-IB", "/package/provider.py"],
                          stdin=json.dumps(inputs, allow_nan=False), timeout=6)
    result = decode_value(message.encode())
    require(isinstance(result, dict), "provider.py")
    return result
