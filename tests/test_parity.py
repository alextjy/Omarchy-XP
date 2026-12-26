"""Start at the GUI declarations so a missing CLI and MCP operation cannot pass together."""
import json
from pathlib import Path
import re
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

from luna_installer.control.catalog import ANDROID_PACKAGE, OPERATIONS


ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "alextjy.luna"
NATIVE = PLUGIN / "files/src"
PHONE = ROOT / "android/src" / ANDROID_PACKAGE.replace(".", "/")


def source(name):
    return (PLUGIN / name).read_text()


def native(name):
    return (NATIVE / name).read_text()


def between(text, start, end):
    return text.split(start, 1)[1].split(end, 1)[0]


def quoted(text):
    return set(re.findall(r'"([^"]*)"', text))


def properties(operation):
    return OPERATIONS[operation].schema()["properties"]


def enum(operation, field="action"):
    return set(properties(operation)[field]["enum"])


class GuiParityTests(unittest.TestCase):
    def test_preference_controls_match_the_exported_keys(self):
        with tempfile.TemporaryDirectory() as home:
            env = {"HOME": home, "XDG_RUNTIME_DIR": home, "TMPDIR": home, "PATH": "/usr/bin",
                   "LANG": "C.UTF-8", "QT_QPA_PLATFORM": "no-display"}
            settings = json.loads(subprocess.check_output([ROOT / "luna", "config", "list"], env=env,
                                                           timeout=20))["settings"]

        preferences = source("LunaPreferences.qml")
        roots = set(re.findall(r"readonly property \w+ \w+:\s*model\.(\w+)", preferences))
        self.assertEqual(roots, {key.split(".")[0] for key in settings})
        theme = source("ThemeSettings.qml")
        controls = set(re.findall(r'\bkey:\s*"(\w+)"', theme))
        direct = roots - {"inputSources", "resources", "windows", "selection"}
        # Sort direction and icon placement are written as a group by Desktop.
        writes = {"descending", "sortMode", "order", "positions"}
        for path in PLUGIN.glob("*.qml"):
            writes.update(re.findall(r'preferences\.update\(\{\s*(\w+)', path.read_text()))
        self.assertEqual(direct, (controls | writes) & direct)
        self.assertIn("...dialog.preferences.sortModes", theme)
        sort = between(source("Settings.js"), "var sortModes = [", "]")
        self.assertEqual(set(settings["sortMode"]["choices"]), quoted(sort))

        directions = quoted(between(theme, "property var keys: edges", "property string current:"))
        axes = quoted(re.search(r'model: (\[[^]]+\])\s*delegate: Row \{\s*id: mapping', theme)[1])
        targets = quoted(between(theme, "model: targets.paired ?", ": [targets.modelData]"))
        windows = (controls - direct - {"themeAutoInstall", "autoUpdateAppImages"}) | directions | {prefix + suffix for prefix in targets for suffix in axes}
        defaults = between(source("WindowOptions.js"), "var defaults = {", "}")
        self.assertEqual(windows, set(re.findall(r"\b(\w+):", defaults)))
        resources = set(re.findall(r'option:\s*"(\w+)"', source("ResourceSettings.qml")))
        resources.update(re.findall(r'\b(\w+):\s*Stats\.metrics', source("ResourceItems.qml")))
        inputs = set(re.findall(r'option:\s*"(\w+)"', theme))
        inputs.update(quoted(between(source("InputRules.qml"), "section: shortcut ?", "\n")))
        expected = direct.copy()
        selection = set(re.findall(r'setSelection\(\{(\w+)', source("SelectionSettings.qml")))
        for group, keys in [("windows", windows), ("resources", resources), ("inputSources", inputs),
                            ("selection", selection)]:
            expected.update(group + "." + key for key in keys)
        self.assertEqual(set(settings), expected)
        devices = set(re.findall(r'logi\.edit\("([^"]+)"', theme))
        for key in ("before", "draft"):
            self.assertEqual(devices, properties("devices.configure")[key]["properties"].keys())
        self.assertEqual(set(settings["inputSources.shortcuts"]["sources"]),
                         quoted(between(source("InputOptions.js"), "var actions = [", "]")))
        self.assertEqual(set(settings["touchRules"]["actions"]["windowTab"]) - enum("windows.action"), set())

    def test_window_workspace_system_and_resource_actions(self):
        snap = quoted(between(source("frame/snap.hpp"), "array actionNames{", "};"))
        self.assertEqual(enum("windows.action"), (snap - {"disabled"}) | {"togglePin", "toggleFloat", "middle", "focus"})
        options = source("WindowOptions.js")
        self.assertEqual(enum("windows.action", "grid"), quoted(between(options, "var grids = [", "]")))
        bar = quoted(between(options, "var barActions = [", "]"))
        self.assertEqual(enum("workspaces.action"), (bar - {"disabled"}) | {"switchPrev", "switchNext"})
        system = between(source("TouchOptions.js"), "var systemActions = {", "}")
        self.assertEqual(enum("desktop.action"), set(re.findall(r"(\w+):", system)) | {"start"})
        view = source("ResourceViewer.qml")
        periods = json.loads(re.search(r"property var periods:\s*(\[.*?\])", view)[1])
        self.assertEqual(set(periods), enum("resources.history", "minutes"))
        columns = between(source("ResourceStats.js"), "function processColumns(", "function processRows(")
        self.assertEqual(enum("resources.processes", "sort"), quoted(columns) - {"disk"})

    def test_file_actions_and_explorer_preferences(self):
        actions = between(native("operations.h"), "enum class Action {", "};")
        modes = {name.strip() for name in actions.split(",")}
        handler = native("control.cpp")
        dispatch = between(handler, "QHash<QString, Action> actions{", "if (!actions.contains")
        operations = re.findall(r'\{"([\w.]+)", Action::(\w+)\}', dispatch)
        # Extraction into an existing directory switches the same request to ExtractHere.
        variants = set(re.findall(r'item\.action = Action::(\w+);', handler))
        self.assertEqual(modes, {mode for _, mode in operations} | variants)
        self.assertLessEqual({name for name, _ in operations}, OPERATIONS.keys())
        commands = native("commands.cpp")
        settings = set()
        for file in NATIVE.glob("*.cpp"):
            if file.name not in ("control.cpp", "clamav_threats.cpp"):
                settings.update(re.findall(r'\bsettings\.(?:value|setValue)\("(\w+)"', file.read_text()))
        settings.update(re.findall(r'\btoggle\([^\n]+,\s*"(\w+)"\);', commands))
        fields = properties("files.configure")["changes"]["properties"]
        self.assertEqual(set(fields), settings)
        views = between(commands, "const QStringList names{", "};")
        self.assertEqual(fields["view"]["maximum"], views.count("tr(") - 1)
        for name in ("files.list", "files.search", "files.drives", "trash.list"):
            self.assertLessEqual({"filter", "sort", "descending"}, properties(name).keys())
            self.assertEqual(enum(name, "sort"), quoted(between(handler, "QStringList columns{", "};")))

    def test_network_controls_match_nested_schemas(self):
        tailscale = native("tailscale_settings.cpp")
        keys = set(re.findall(r'(?:option\(\w+, |entry\(|setObjectName\()"([\w-]+)"', tailscale)) - {"help"}
        self.assertEqual(keys, properties("tailscale.configure")["changes"]["properties"].keys())
        editor = native("mihomo.cpp") + native("mihomo_settings.cpp")
        ports = quoted(between(native("mihomo.h"), "QStringList portKeys{", "};"))
        gui = {key: "integer" for key in ports}
        types = {"check": "boolean", "choice": "string", "number": "integer", "listField": "array",
                 "textField": "string", "text": "string", "integer": "integer", "flag": "boolean",
                 "list": "array", "masked": "string"}
        for kind, key in re.findall(r'\b(' + "|".join(types) + r')\("([a-z0-9.-]+)"', editor):
            if key == "tun.":
                continue
            if kind in ("flag", "list"):
                key = "tun." + key
            gui[key] = types[kind]
        for key, kind in (("tuic-server.users", "object"), ("tuic-server.token", "array")):
            self.assertIn(key, gui)
            gui[key] = kind
        schema = {}
        for name, field in properties("mihomo.configure")["changes"]["properties"].items():
            if "properties" in field:
                for key, spec in field["properties"].items():
                    schema[name + "." + key] = spec
            else:
                schema[name] = field
        self.assertEqual({key: spec["type"] for key, spec in schema.items()}, gui)
        for key, choices in re.findall(r'choice\("([\w.-]+)", \{(.*?)\}\)\)', editor, re.S):
            self.assertEqual(set(schema[key]["enum"]), set(re.findall(r'\{"([^"]+)"', choices)))
        low, high = re.search(r"testTimeout->setRange\((\d+), (\d+)\)", editor).groups()
        timeout = properties("mihomo.delay")["timeout"]
        self.assertEqual((timeout["minimum"], timeout["maximum"]), (int(low), int(high)))

    def test_package_views_and_sources(self):
        header = native("package_browser.h")
        sources = quoted(between(header, "corePackageSources{", "QString sourceTitle"))
        reasons = re.findall(r'addReason\((\w+),', native("package_browser.cpp"))
        self.assertEqual(enum("packages.list", "reason"), {reason.lower() for reason in reasons})
        for name in ("packages.list", "packages.updates", "packages.change"):
            self.assertEqual(sources, enum(name, "source"))
        self.assertEqual(properties("packages.updates")["details"]["type"], "boolean")
        batch = properties("packages.batch")["targets"]["items"]["properties"]
        self.assertEqual(set(batch["source"]["enum"]), sources)
        self.assertEqual(enum("packages.batch", "operation"), enum("packages.change", "operation"))
        self.assertEqual(set(properties("packages.upgrade")["sources"]["items"]["enum"]), sources)

    def test_picture_tools_and_preview_parameters(self):
        pictures = native("conversion_dialog.cpp")
        formats = quoted(between(native("conversion.cpp"), "mode == Mode::Compress ? QStringList{", "}"))
        self.assertEqual(formats, enum("files.compressImages", "format"))
        for control, key in (("quality", "quality"), ("limit", "maxEdge")):
            bounds = re.search(control + r"->setRange\((\d+), (\d+)\)", pictures)
            for name in ("files.compressImage", "files.compressImages"):
                spec = properties(name)[key]
                self.assertEqual((spec["minimum"], spec["maximum"]), tuple(map(int, bounds.groups())))
        options = set(re.findall(r'(?:args\.value|options\.take)\("(\w+)"', native("preview.cpp")))
        self.assertEqual(properties("files.preview").keys(), options | {"path"})
        self.assertEqual(properties("archive.preview").keys(), (options - {"step"}) | {"path", "member", "password"})

    def test_clamav_editor_fields_and_bounds(self):
        source = native("clamav_config.cpp")
        gui = between(source, "if (daemon) {", "auto *buttons")
        api = between(source, 'option("LogTime", "boolean");', "for (auto it = patch")
        for fields, schema in zip(gui.split("} else {", 1), api.split("} else {", 1), strict=True):
            keys = set(re.findall(r'(?:check|number|sizeLimit)\(\w+, "(\w+)"', fields))
            if "OnAccessPrevention" in keys:
                keys.add("OnAccessIncludePath")
            self.assertEqual(keys, set(re.findall(r'"([A-Z]\w+)"', schema)) | {"LogTime"})
            for key, high, low in re.findall(r'number\(\w+, "(\w+)", tr\("[^"]+"\), (\d+)(?:, (\d+))?\)', fields):
                self.assertIn(f'option("{key}", "integer", {low or 1}, {high})', schema)

    def desktop_bindings(self):
        bindings = {
            "desktop.open": "open binOpen explore", "desktop.refresh": "refresh",
            "desktop.settings": "themeSettings resource.settings", "config.list": "arrange", "config.set": (
                "autoArrange alignToGrid show sort sortSize sortType sortModified resource. resource.items resource.hide"),
            "resources.open": "resource.viewer resource.open", "clipboard.copy": "copy",
            "clipboard.cut": "cut", "clipboard.paste": "paste pasteShortcut", "clipboard.copyShortcuts": "copy",
            "clipboard.pasteShortcuts": "paste pasteShortcut", "files.move": "moveHere rename", "files.open": "openFolder",
            "files.copy": "copyHere", "files.trash": "delete", "files.link": "linkHere",
            "files.properties": "fileProperties", "apps.properties": "fileProperties",
            "shortcuts.edit": "add new createShortcut delete", "shortcuts.undo": "undo",
            "trash.empty": "emptyBin", "trash.properties": "binProperties", "archive.test": "archiveTest",
            "archive.extract": "archiveExtract archiveExtractHere archiveExtractTo",
            "archive.create": "archiveCreate archive7z archiveZip", "avatar.set": "avatar",
            "system.set": "language", "wallpaper.set": "wallpaper", "packages.updates": "updates",
            "cables.list": "cables", "system.about": "properties",
            "widget.list": "widget.tab widget.edit widget.add",
            "widget.settings": "widget.enabled widget.lockAll",
            "widget.set": ("widget.resize widget.style widget.lock widget.small widget.medium widget.large "
                           "widget.default widget.classic widget.glass widget.minimal"),
            "widget.duplicate": "widget.duplicate", "widget.remove": "widget.remove",
        }
        labels = set(re.findall(r'(?:case |row\()"([^"]+)"', source("Desktop.qml")))
        # Password prompts and entering drag mode stay interactive.
        interactive = {
            "cancel", "installThemeUpdate", "privacy", "privacyPanel", "volumes", "volumeNew", "volumeOpen",
            "volumePanel", "volumeAdd", "volumeCreate", "ageFiles", "agePanel", "ageEncrypt", "ageDecrypt",
            "ageInspect", "vaults", "vaultPanel", "vaultOpen", "vaultNew", "vaultCreate", "vaultAdd",
            "widget.", "widget.layout",
        }
        self.assertEqual(labels, {key for ids in bindings.values() for key in ids.split()} | interactive)
        return set(bindings)

    def native_bindings(self):
        # Match labels within their original window. A second "Refresh" in an
        # unrelated tool must not cover removal of this tool's refresh command.
        controls = {
            "age": {"": "Add files…|Add folder…|Browse…|Close|Continue|Plugin…|Public keys…|Remove"},
            "appimage_dialog": {"": "Apply general preset|Browse…|Change icon…|Install|Restore defaults|Save|Use original"},
            "conversion_dialog": {"": ("Add Files|Cancel|Close|Compress|Configure destination|Convert|Destination…|"
                                       "Remove|Upload|Upload remaining")},
            "cryptomator_panel": {"": ("Add files…|Add folder…|Add to this vault|Cancel|Choose folder…|Close|"
                                       "Cryptomator Desktop…|Lock|Manage in Desktop…|Mount options…|Open|"
                                       "Open vault in Desktop…|Refresh|Select file…")},
            "filechooser": {"": "Cancel|Replace"},
            "localsend_web": {"": "Copy link|Stop sharing"},
            "privacy": {"": ("Close|Cryptomator Control Panel|Encryption Control Panel|Encryption and Privacy|"
                             "Mount and open with VeraCrypt…|Open Cryptomator…|Unlock and open vault…|"
                             "VeraCrypt Control Panel|age Control Panel")},
            "remotedrives": {"": "Connect"},
            "veracrypt": {"": "Browse…|Cancel|Create"},
            "veracrypt_panel": {"": ("About VeraCrypt|Add files…|Add folder…|Auto-mount devices|Back up volume header…|"
                                     "Change password, PIM or keyfiles…|Choose folder…|Close|Create volume…|Dismount|"
                                     "Dismount all|Generate keyfiles…|Hidden volume or device in VeraCrypt…|"
                                     "Manage security token keyfiles…|Mount and add|Mount and open|Mount favorite volumes|"
                                     "Mount options…|Open|Open VeraCrypt…|Properties|Refresh|Restore volume header…|"
                                     "Run self-tests|Select device…|Select file…|VeraCrypt command reference|"
                                     "VeraCrypt settings, favorites and benchmarks…")},
            "addressedit": {
                "files.terminal": "Open in terminal", "files.open": "Go to folder|Open in New Tab",
                "clipboard.copyPaths": "Copy path|Copy current path",
            },
            "archive_dialog": {
                "": "Browse…|Close", "archive.create": "Create", "archive.extract": "Extract All|Extract Selected",
                "archive.list": "Unlock", "archive.update": "Rename|Add Files|Add Folder|Delete",
                "archive.test": "Test", "archive.preview": "View",
            },
            "clamav": {
                "": "Close|Minimize", "clamav.service": "Start|Stop|Restart|Update now|Reload database|Start at boot",
                "clamd.settings clamd.configure": "Protection settings…",
                "freshclam.settings freshclam.configure": "Update settings…",
                "clamav.status": "Refresh", "clamav.quick": "Quick scan", "clamav.history": "Review threats",
            },
            "clamav_agent": {"clamav.analysis clamav.askAgent": "Send"},
            "clamav_config": {"clamd.configure": "Add folder…|Remove folder"},
            "clamav_scan": {
                "": "Browse…", "clamav.settings clamav.configure": "Scan options…",
                "clamav.reset": "Restore defaults", "clamav.scan jobs.start": "Start scan|Save report…",
                "jobs.cancel": "Stop scan", "clamav.history": "Review threats", "clamav.askAgent": "Ask Agent…",
            },
            "clamav_threats": {
                "clamav.askAgent": "Ask Agent…",
                "clamav.handle": "Move to quarantine…|Restore file|Delete permanently…|Dismiss this alert|Reopen alert",
            },
            "commands": {
                "": "Back|Forward|Up|Folders|New Tab|Reopen Closed Tab|Close|Select All|Invert Selection|Connect to Server…|Format Converter|Image Hosting",
                "status": "About My Computer",
                "files.open": "Open|New Window|Open in New Tab|Open in New Window|Open With…|Open Containing Folder",
                "files.list files.drives trash.list": "Refresh",
                "files.settings files.configure": "Show sidebar|Show hidden files and folders|Folder Options…|Add to Favorites",
                "files.help": "Keyboard Shortcuts", "files.search": "Search", "files.preview": "Quick View",
                "files.compressImages": "Reduce File Size", "files.create": "Text Document", "files.mkdir": "Folder",
                "files.move": "Move To Folder…|Rename", "files.copy": "Copy To Folder…",
                "files.copy files.move": "Keep Both|Skip|Replace", "files.link": "Create Shortcut|%1 (create shortcut)",
                "files.properties": "Properties", "files.undo": "Undo", "files.trash trash.erase": "Delete",
                "trash.restore": "Restore", "trash.empty": "Empty Recycle Bin", "clipboard.copyPaths": "Copy path",
                "clipboard.cut": "Cut", "clipboard.copy": "Copy", "clipboard.list clipboard.paste": "Paste|Paste Shortcut",
                "archive.formats archive.create": "Create Archive…|Compressed (zipped) Folder|Add to “%1”",
                "archive.extract": "Extract to Separate Folders|Extract Here|Extract Files…",
                "archive.list": "Compress and Extract", "archive.test": "Test Archive", "localsend.send": "LocalSend",
                "syncthing.status": "Syncthing|Syncthing Manager", "files.usage": "DiskTree", "mole.run": "Mole",
            },
            "components": {"": "Close|Cancel|Cancelling…"},
            "disktree": {
                "": "Back|Forward|Up|Browse…|Clear marks|Mark|Unmark",
                "files.open": "Show in File Manager", "files.trash": "Move to Recycle Bin",
                "files.erase": "Delete permanently…", "files.usage": "Rescan", "jobs.cancel": "Stop",
            },
            "fileprogress": {"jobs.cancel": "Cancel", "jobs.pause": "Pause", "jobs.resume": "Resume"},
            "mihomo": {
                "": "OK|Cancel", "mihomo.settings mihomo.groups": "Refresh|Connect", "mihomo.configure": "Apply",
                "mihomo.delay": "Test latency", "mihomo.reset": "Resume automatic selection",
                "mihomo.select": "Switch node", "mihomo.reload": "Reload configuration file…",
                "mihomo.replace": "Load YAML…",
            },
            "mihomo_activity": {
                "mihomo.connections mihomo.rules mihomo.providers": "Refresh list",
                "mihomo.closeAll": "Close all connections…", "mihomo.health": "Health check",
                "mihomo.rule": "Enable rule|Disable rule", "mihomo.disconnect": "Close connection",
                "mihomo.update": "Update provider",
            },
            "mihomo_settings": {"": "Open file…", "mihomo.replace": "Replace configuration"},
            "mole": {"": "Close"},
            "package_browser": {
                "": "Back|Cancel|Edit settings…|Update from file…", "packages.search": "Search|Search available packages",
                "packages.change packages.batch": "Install|Update|Uninstall", "clipboard.copyText": "Copy package name",
            },
            "preview": {
                "files.preview": "Previous picture|Next picture|Fit to window|Fit width|Play|Pause|Rotate left|Rotate right",
                "files.compressImage": "Reduce File Size",
            },
            "receive": {"": "Browse…|Copy text|Open folder|Rename…|Select all|Select none", "localsend.receive localsend.accept": "Receive", "localsend.reject": "Decline"},
            "localsend_panel": {
                "": ("Add files…|Remove|Close|Add favorite|Apply|Browse…|Clear|Clear history|Copy|Copy address|Copy text|"
                     "Edit…|Folder…|Open|Open folder|Paste|Random name|Receive via link|Restart|Restore defaults|"
                     "Share via link|Start|Stop|Text…|Use system name"), "localsend.discover": "Refresh", "localsend.info": "Enter IP…",
                "localsend.send": "Send", "jobs.cancel": "Cancel",
            },
            "sidebar": {
                "": "Disconnect",
                "files.search": "Search", "jobs.cancel": "Stop", "files.open": "Open in New Tab|Open in New Window",
                "clipboard.copyPaths": "Copy path", "files.usage": "Analyze disk usage with DiskTree",
                "files.configure": "Remove from Favorites",
            },
            "syncthing": {
                "": "Copy path|Open in browser", "syncthing.start": "Start Syncthing",
                "syncthing.devices syncthing.folders syncthing.connections syncthing.folderStatus": "Refresh",
            },
            "tailscale": {
                "": "Cancel|Close", "tailscale.connection": "Connect|Sign in|Disconnect|Add account…|Sign out…",
                "tailscale.status": "Refresh|Show all devices|Properties|Details",
                "tailscale.ip clipboard.copyText": "Copy IP address|Copy IP|Copy %1|Copy",
                "tailscale.ping": "Test connection", "tailscale.settings tailscale.configure": "Choose…|Change settings…",
                "tailscale.help": "Help", "tailscale.tool": "Run|Tailscale tools…",
                "tailscale.console": "Admin console", "tailscale.accounts tailscale.switch": "Switch account…|Switch account",
            },
            "terminal": {"packages.input": "Paste"},
            "updates": {
                "": "Back to list|Minimize|Close", "packages.terminal": "View output",
                "packages.list packages.updates": "Refresh|Errors",
                "packages.upgrade": "Update by source|Update all",
            },
            "virustotal": {
                "": "Browse…|Choose folder…|Loading…|No files in this folder.", "jobs.cancel": "Cancel",
                "virustotal.recent": "New files", "virustotal.hash virustotal.lookup": "Look up SHA-256…",
                "virustotal.upload": "Upload and scan…", "virustotal.report": "Check analysis",
                "clamav.analysis clamav.askAgent": "Ask Agent…",
            },
        }
        button = re.compile(r'\b(?:command|addAction|QPushButton|actionButton|link|addButton|QAction)\('
                            r'(?:art\("[^"]*"\),\s*)?(?:QObject::)?tr\("([^"]+)"')
        tool = re.compile(r'\b(?:tool|button|Sidebar::link)\((?:\w+|"[^"]+"),\s*(?:QObject::)?tr\("([^"]+)"')
        dynamic = re.compile(r'\b(?:\w+(?:Action|Button)|toggle|pause|dismiss|add|mark|confirm|refresh|cancel|boot'
                             r'|button\(QDialogButtonBox::\w+\))->setText\(')
        actual = {}
        for path in NATIVE.glob("*.cpp"):
            text = path.read_text()
            labels = button.findall(text) + tool.findall(text)
            if path.stem == "preview":
                labels += re.findall(r'tool\(\w+, (?:{}|"[^"]*"), tr\("([^"]+)"', text)
            if path.stem == "commands":
                labels += re.findall(r'command\("([^"]+)"', text)
            for line in text.splitlines():
                if dynamic.search(line):
                    labels.extend(re.findall(r'tr\("([^"]+)"', line))
            if labels:
                actual[path.stem] = {label.replace("&", "") for label in labels}
        self.assertEqual(actual.keys(), controls.keys())
        for name, mapping in controls.items():
            with self.subTest(window=name):
                self.assertEqual(actual[name], {label for group in mapping.values() for label in group.split("|")})
        return {operation for mapping in controls.values() for key in mapping for operation in key.split()}

    def test_settings_pages_and_prompt_actions(self):
        theme = source("ThemeSettings.qml")
        pages = re.findall(r'\bsection: "\w+", id: "([\w.]+)"', source("SettingsNavigation.qml"))
        pages_source = theme + source("OmarchySettings.qml") + source("OmarchyPlugins.qml")
        visible = set(re.findall(r'\b(?:page === |tab: )"([\w.]+)"', pages_source))
        self.assertCountEqual(pages, visible)
        self.assertEqual(visible, enum("desktop.settings", "page"))
        touch_page = re.search(r'id: touchEditor\s+tab: "(\w+)"', theme)[1]
        self.assertEqual(visible, {"desktop", "settingsStart", "resourceTab", "settingsSystem", "logiTab",
                                   "settingsAbout", "settingsSnap", "titleGestures", "settingsBar", "settingsLayout",
                                   "clipTab", "shelfTab", "calendarSettings", "nearbyTab", "hotCorners", "touchpadTab", "abcmTab",
                                   "settingsMcp", "widget.tab", "omarchySettings", "omarchyPlugins",
                                   touch_page, "sensitivity", "inputTab", "inputRules", "settingsKeys"})
        prompts = set(re.findall(r'(?:prompt\.request|dialog\.(?:configure|pick))\("(\w+)"', theme))
        self.assertEqual(prompts, {"close", "wallpaper", "add", "language", "uninstall", "avatar",
                                   "updates", "cables", "reset", "installThemeUpdate"})

    def test_builtin_assets_match_the_gui_choices(self):
        avatars = quoted(between(source("Avatar.qml"), "property var names: [", "]"))
        self.assertEqual(avatars, {p.stem for p in (PLUGIN / "avatars").glob("*.png")})
        thumbnails = {p.name for p in (PLUGIN / "wallpaper/thumbnails").glob("*.webp")}
        self.assertEqual(thumbnails, {p.name for p in (ROOT / "backgrounds").glob("*.webp")})

    def test_filters_and_scan_options_follow_the_native_controls(self):
        for window, widget, operation, field, labels in [
            ("tailscale", "deviceFilter", "tailscale.status", "state",
             {"All devices": "all", "Online": "online", "Offline": "offline", "Exit nodes": "exit"}),
            ("clamav_threats", "filter", "clamav.history", "view",
             {"Pending threats": "pending", "Quarantine": "quarantine", "Handled detections": "handled"}),
            ("disktree", "mode", "files.usage", "metric", {"Size": "size", "Files": "files", "Age": "age"}),
        ]:
            names = between(native(window + ".cpp"), widget + "->addItems({", "})")
            self.assertEqual(quoted(names), labels.keys())
            self.assertEqual(enum(operation, field), set(labels.values()))
        for operation in ("tailscale.status", "mihomo.groups", "mihomo.connections", "mihomo.rules", "mihomo.providers"):
            self.assertEqual(properties(operation)["filter"]["type"], "string")
        scan = native("clamav_scan.cpp")
        limits = tuple(map(int, re.search(r"value->setRange\((\d+), (\d+)\)", scan).groups()))
        fields = properties("clamav.configure")["changes"]["properties"]
        expected = {}
        for group in ("checks", "formats", "limits"):
            flags = between(scan, "const Option " + group + "[] = {", "};")
            for flag in re.findall(r'\{"([\w-]+)"', flags):
                expected[flag] = ({"type": "integer", "minimum": limits[0], "maximum": limits[1]}
                                  if group == "limits" else {"type": "boolean"})
        self.assertEqual(fields, expected)

    def test_nearby_controls_share_modes_limits_and_session(self):
        logic = source("lock/Nearby.js")
        self.assertEqual(enum("nearby.mode", "mode"), quoted(between(logic, "var modes = [", "]")))
        limits = properties("nearby.threshold")["near"]
        self.assertIn(f"value.near >= {limits['minimum']} && value.near <= {limits['maximum']}", logic)
        buttons = set(map(int, re.findall(r"delta: (-?\d+)", source("NearbySettings.qml"))))
        self.assertEqual(enum("nearby.adjust", "delta"), buttons)
        for name, spec in OPERATIONS.items():
            if name.startswith("nearby."):
                self.assertTrue(spec.live)
                self.assertEqual(set(spec.scopes), {"security", "devices"})

    def test_android_package_matches_shelf_provider_and_remote_view(self):
        manifest = ET.parse(ROOT / "android/AndroidManifest.xml").getroot()
        self.assertEqual(manifest.get("package"), ANDROID_PACKAGE)
        authority = manifest.find("application/provider").get("{http://schemas.android.com/apk/res/android}authorities")
        self.assertEqual(authority, ANDROID_PACKAGE + ".shelf")
        self.assertIn(f'AUTHORITY = "{authority}"', (PHONE / "ShelfProvider.java").read_text())
        layout = ET.parse(ROOT / "android/res/layout/remote.xml")
        self.assertIsNotNone(layout.find(f".//{ANDROID_PACKAGE}.RemoteScreen"))

    def test_remote_phone_gestures_and_scopes(self):
        screen = (PHONE / "RemoteScreen.java").read_text()
        activity = (PHONE / "RemoteActivity.java").read_text()
        gestures = set(re.findall(r'pointer\("([a-z]+)"', screen))
        self.assertIn('? "down" : "up"', screen)
        self.assertEqual(gestures | {"up", "down"}, enum("remote.pointer", "kind"))
        self.assertEqual(set(re.findall(r'key\(R.id.remote_\w+, "(\w+)"', activity)), enum("remote.type", "key"))
        for name, spec in OPERATIONS.items():
            if name.startswith("remote."):
                self.assertTrue(spec.live)
                scopes = {"desktop", "files"}
                if name not in ("remote.list", "remote.launch", "remote.focus"):
                    scopes.update(("network", "transfer", "devices", "security"))
                self.assertEqual(set(spec.scopes), scopes)

    def test_gui_bindings_and_control_catalog_match_both_ways(self):
        mapped = self.desktop_bindings() | self.native_bindings()
        shelf = (PHONE / "ShelfActivity.java").read_text() + (PHONE / "ShelfEditor.java").read_text()
        provider = (PHONE / "ShelfProvider.java").read_text()
        for action, binding in {
            "list": "store.list(", "read": "store.read(", "save": "store().save(",
            "import": "store.load(", "export": "Intent.ACTION_CREATE_DOCUMENT", "delete": "store.delete(",
            "favorite": "store.favorite(", "copy": "setPrimaryClip(", "share": "Intent.createChooser(",
        }.items():
            self.assertIn(binding, shelf)
            self.assertIn(f'"{action}"', provider)
            mapped.add("phoneShelf." + action)
        commands = set(re.findall(r'add\(tr\("[^"]*"\), \{"([^"]+)"', native("mole.cpp")))
        self.assertEqual(enum("mole.run", "command"), (commands - {"--version"}) | {"version", "applications"})
        # Actions outside literal menus, including dynamic lists and system-backed panels.
        sources = {
            "WidgetSettings.qml": ('project.submit("create"', "widget.create widget.preview widget.install "
                                   "widget.uninstall widget.place widget.reload widget.rollback widget.skill"),
            "WidgetRequest.qml": ('spec.isolated ? "frame"', "widget.frame widget.data"),
            "ThemeSettings.qml": ("resetWindowOptions", "config.list config.get config.set config.apply config.reset lifecycle.uninstall"),
            "NearbySettings.qml": ("control.run(", "nearby.status nearby.pair nearby.cancel nearby.trust nearby.forget "
                                   "nearby.preview nearby.mode nearby.threshold nearby.adjust nearby.calibrate "
                                   "remote.start remote.status remote.stop"),
            "RemoteControl.qml": ("taskbar.switchTo(task)", "remote.list remote.focus remote.launch remote.view "
                                  "remote.pointer remote.type"),
            "AboutSettings.qml": ('"doctor"', "lifecycle.doctor"),
            "WallpaperSettings.qml": ("page.choose(", "wallpaper.list wallpaper.set wallpaper.next"),
            "AvatarPicker.qml": ("avatar-image", "avatar.list avatar.set avatar.import"),
            "ShortcutPicker.qml": ("signal chosen", "shortcuts.list shortcuts.set shortcuts.edit"),
            "SystemSounds.qml": ("pw-play", "sounds.list sounds.play"),
            "OpenLogi.qml": ("function apply(", "devices.list devices.start devices.configure"),
            "CablePeek.qml": ("--eject", "cables.list cables.eject"),
            "InputSources.qml": ("onInputCommand", "input.list input.switch"),
            "SelectionBar.qml": ("bar.invoke(", "selection.list selection.show selection.invoke selection.dismiss"),
            "StartMenu.qml": ("launch(row.action)", "menu.list menu.activate apps.list apps.launch system.list system.get system.set"),
            "DesktopIcons.qml": ("signal activate", "desktop.icons desktop.open desktop.refresh"),
            "TouchOptions.js": ("systemActions", "desktop.action windows.action workspaces.action"),
            "Tasks.qml": ("workspaces.lua", "windows.list windows.workspace workspaces.list workspaces.focus workspaces.reorder"),
            "frame/frame.cpp": ("showDesktop", "windows.move windows.resize desktop.show"),
            "TrayButton.qml": ("tray.expanded", "tray.list tray.drawer tray.set"),
            "ShelfEntries.qml": ("row.sourceLabel", "clipboard.sources"),
            "PhoneClipboard.qml": ('action === "clipboardStatus"', "phoneShelf.clipboardStatus phoneShelf.syncClipboard"),
            "NotificationStyle.qml": ("service.keyboardOrder", "notifications.count notifications.list notifications.activate "
                                      "notifications.close notifications.history notifications.dismiss notifications.clear"),
            "ResourceViewer.qml": ("viewer.setPaused(", "resources.snapshot resources.history resources.pause resources.open"),
            "ResourceProcesses.qml": ("Stats.processRows(", "resources.processes"),
            "files/src/mole.cpp": ("--whitelist", "mole.settings mole.configure"),
            "files/src/components.cpp": ("requireComponent(", "lifecycle.component"),
            "files/src/fileprogress.cpp": ("connect(pause", "jobs.start jobs.get jobs.cancel jobs.pause jobs.resume"),
        }
        for file, (control, names) in sources.items():
            self.assertIn(control, source(file), file)
            mapped.update(names.split())
        # Transport helpers and commands provided by the installer and external clients.
        helpers = {
            "widget.validate",
            # The embedded Syncthing web interface owns its device and share controls.
            "syncthing.add", "syncthing.pause", "syncthing.update", "syncthing.scan", "syncthing.remove",
            "capabilities", "config.export", "snapshot.list", "snapshot.create", "snapshot.restore",
            "snapshot.diff", "snapshot.delete", "jobs.list", "jobs.delete", "lifecycle.install", "lifecycle.update",
            "lifecycle.rollback", "tailscale.netcheck", "tailscale.send", "tailscale.receive", "mihomo.version",
        }
        self.assertEqual(set(OPERATIONS), mapped | helpers)
