"""Validate the translation contracts shared by the shell, native tools and installer."""
import ast
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest
from xml.etree import ElementTree


ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "alextjy.luna"
CHINESE = ("zh-CN", "zh-TW")
LANGUAGES = (*CHINESE, "hi", "es-MX", "ar", "fr", "bn", "pt", "pt-BR", "id", "ur")
PLURALS = {
    "ar": {"zero", "one", "two", "few", "many", "other"},
    "es-MX": {"one", "many", "other"}, "fr": {"one", "many", "other"},
    "pt": {"one", "many", "other"}, "pt-BR": {"one", "many", "other"},
    "id": {"other"},
}


def catalog(directory, language):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f"Duplicate translation in {directory}/{language}: {key}")
            result[key] = value
        return result

    path = directory / (language + ".json")
    return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique)


def placeholders(text):
    return sorted(re.findall(r"%\d+|\{\d+\}|%\(\w+\)[rs]|%[sr]", text))


class TranslationTests(unittest.TestCase):
    def test_keys_and_substitutions(self):
        for directory in ("i18n", "lock/i18n", "files/i18n", "i18n/cli"):
            folder = PLUGIN / directory
            english = catalog(folder, "en") if (folder / "en.json").exists() else None
            source = english or {key: key for key in catalog(folder, "zh-CN")}
            for language in LANGUAGES:
                translated = catalog(folder, language)
                self.assertFalse(set(translated) ^ set(source), (directory, language, set(translated) ^ set(source)))
                for key, value in translated.items():
                    original = source[key]
                    if isinstance(original, dict):
                        self.assertEqual(set(original), {"one", "other"}, key)
                        self.assertTrue(original["one"].strip(), key)
                        if language not in CHINESE:
                            self.assertIsInstance(value, dict, (language, key))
                            self.assertEqual(set(value), PLURALS.get(language, {"one", "other"}), (language, key))
                        original = original["other"]
                    else:
                        self.assertIsInstance(value, str, (language, key))
                    forms = value if isinstance(value, dict) else {"other": value}
                    for form, text in forms.items():
                        self.assertTrue(text.strip() and original.strip(), key)
                        expected = placeholders(original)
                        if key in ("updateHours", "updateMinutes") and form == "one" and "%1" not in text:
                            expected = []
                        self.assertEqual(expected, placeholders(text), (language, key, form))

    def test_shell_and_lock_labels(self):
        for base in (PLUGIN, PLUGIN / "lock"):
            labels = catalog(base / "i18n", "en")
            for path in [*base.glob("*.qml"), *base.glob("*.js")]:
                text = path.read_text()
                keys = re.findall(r'\b(?:strings|translations)\.tn?\(\s*"([^"]+)"\s*[,)]', text)
                if path.name.startswith("Resource"):
                    keys.extend("resource." + key for key in re.findall(
                        r'\b(?:monitor|viewer|host)\.(?:t|countText)\("([^"]+)"\s*[,)]', text))
                self.assertFalse(set(keys) - labels.keys(), (path.name, set(keys) - labels.keys()))

        labels = catalog(PLUGIN / "i18n", "en")
        for key in ("copy", "cut", "paste", "link", "mail", "folder", "search", "translate", "upper", "lower", "join", "custom"):
            self.assertIn("clip." + key, labels)
        for key in ("notes", "tasks", "clipboard", "files", "trash", "pin", "addTask", "conflict",
                    "newList", "newNote", "listTitle", "noteTitle", "error", "retry", "dropFiles", "dropClip"):
            self.assertIn("shelf." + key, labels)
        for name in ("SettingsNavigation.qml", "ThemeSettings.qml", "OpenLogiDesktop.qml"):
            for key in re.findall(r'"(logi(?:Feature)?\.\w+)"', (PLUGIN / name).read_text()):
                self.assertIn(key, labels, name)
        # The desktop view and OpenLogi helper return codes for the QML page to translate.
        for message in re.findall(r'\bfail\((.*)\);', (PLUGIN / "capture/logitech.cpp").read_text()):
            for key in re.findall(r'"(\w+)"', message):
                self.assertIn("logi." + key, labels)
        for key in re.findall(r'raise DeviceError\("(\w+)"\)', (PLUGIN / "openlogi.py").read_text()):
            self.assertIn("logi." + key, labels)
        builtins = json.loads((PLUGIN / "widgets/catalog.json").read_text())
        widget_keys = {entry["template"] for entry in builtins}
        widget_keys.update("source." + key for key in ("system", "media", "battery", "network", "gpu", "updates"))
        widget_keys.update(("localData", "useLocal", "useNetwork", "allowFeeds"))
        widget_keys.update(("sunny", "cloudy", "fog", "rain", "storm", "snow", "newYear", "christmas",
                            "spring", "lantern", "dragon", "moon", "lunarDate", "leapDate", "missing",
                            "ready", "outdated", "external", "installSkill", "updateSkill", "removeSkill",
                            "classic", "glass", "minimal", "top-right", "top-left", "bottom-left", "bottom-right",
                            "center", "play", "pause", "start", "error", "loading", "offline", "weatherError"))
        for path in [PLUGIN / "WidgetSettings.qml", *(PLUGIN / "widgets").glob("*.qml")]:
            widget_keys.update(re.findall(r'\b(?:api|panel)\.t\("([^"]+)"\)', path.read_text()))
        self.assertFalse({"widget." + key for key in widget_keys} - labels.keys())
        key_codes = (PLUGIN / "TouchOptions.js").read_text().split("var codes = {")[1].split("}")[0]
        for name in re.findall(r"\b([A-Za-z]{2,}): \d+", key_codes):
            self.assertIn("key." + name, labels)
        for photo in (PLUGIN / "avatars").glob("*.png"):
            self.assertIn("avatar." + photo.stem, labels)
        for image in (ROOT / "backgrounds").glob("*.webp"):
            self.assertIn("wallpaper." + image.name, labels)
        for key in ("off", "lid", "lock", "touch", "auto", "armed", "arming", "pair", "trust"):
            self.assertIn("nearby." + key, labels)
        for state in ("off", "starting", "waiting", "connected", "paused", "expired", "failed"):
            self.assertIn("remote." + state, labels)

    def test_android_labels(self):
        def keys(locale):
            file = ROOT / "android/res" / locale / "strings.xml"
            strings = ElementTree.parse(file).findall("string")
            for string in strings:
                self.assertTrue((string.text or "").strip(), (file, string.get("name")))
            return sorted(string.attrib["name"] for string in strings)

        english = keys("values")
        self.assertTrue(english)
        for locale in ("values-zh-rCN", "values-zh-rTW"):
            self.assertEqual(keys(locale), english)

    def test_abcm_sections_and_controls(self):
        labels = catalog(PLUGIN / "i18n", "en")
        schema = (PLUGIN / "abcm/luna_abcm.schema.yaml").read_text()
        page = (PLUGIN / "AbcmSettings.qml").read_text()
        keys = re.findall(r"^(\w+):", schema, re.M)
        keys.extend(re.findall(r'(?:panel\.t\(|\bkey: )"(\w+)"', page))
        keys.extend(("inline_ascii", "commit_text", "commit_code", "clear", "noop", "set_ascii_mode",
                     "unset_ascii_mode", "applying", "loading"))
        for key in keys:
            self.assertIn("abcm." + key, labels)
        self.assertIn("abcmTab", labels)

    def test_native_tools(self):
        folder = PLUGIN / "files"
        labels = catalog(folder / "i18n", "zh-CN")
        # C++ joins adjacent string literals even across source lines.
        literal = r'"(?:[^"\\]|\\.)*"'
        for path in (folder / "src").glob("*.[ch]*"):
            text = path.read_text()
            for value in re.findall(r'\btr\(\s*(' + literal + r'(?:\s*' + literal + r')*)', text):
                self.assertIn(ast.literal_eval("(" + value + ")"), labels, path.name)
        scan = (folder / "src/clamav_scan.cpp").read_text()
        for group in re.findall(r"const Option \w+\[\] = \{(.*?)\};", scan, re.S):
            for label in re.findall(r'\{"[^"]+", "([^"]+)"', group):
                self.assertIn(label, labels)

    def test_helper_messages(self):
        labels = catalog(PLUGIN / "i18n/cli", "zh-CN")
        self.assertIn(ast.get_docstring(ast.parse((ROOT / "luna").read_text())), labels)
        from luna_installer.control.common import MESSAGES
        from luna_installer.control.server import TOOLS

        for key in [*MESSAGES.values(), *(description for _, description in TOOLS.values())]:
            self.assertIn(key, labels)
        paths = [ROOT / "luna", *(ROOT / "luna_installer").rglob("*.py"), *PLUGIN.glob("*.py"),
                 PLUGIN / "desktop-files", PLUGIN / "files/integration.py"]
        for path in paths:
            for call in ast.walk(ast.parse(path.read_text())):
                if not isinstance(call, ast.Call) or not isinstance(call.func, ast.Name) or call.func.id != "tr":
                    continue
                if isinstance(call.args[0], ast.Constant):
                    self.assertIn(call.args[0].value, labels, path.name)
        for name in ("luna-bar", "luna-lock", "alextjy.luna/update", "alextjy.luna/files/build"):
            text = (ROOT / name).read_text()
            for key in re.findall(r'(?:\btranslate|\bfail|luna_i18n\.py") "([^"$]+)"', text):
                self.assertIn(key, labels, name)

    def test_installed_plugin_metadata(self):
        bar = json.loads((PLUGIN / "manifest.json").read_text())
        lock = {"id": "alextjy.luna-lock", "name": "Lock Screen", "description": "Session lock",
                "omarchy": {"clonedFrom": "omarchy.lock"}, "entryPoints": {"service": "Service.qml"}}
        with tempfile.TemporaryDirectory() as tmp:
            setting = Path(tmp) / "language"
            env = dict(os.environ, OMARCHY_LANGUAGE_FILE=str(setting))

            def render(source):
                result = subprocess.run(["python3", "-B", PLUGIN / "luna_i18n.py", "--manifest"],
                                        input=json.dumps(source), text=True, env=env,
                                        capture_output=True, check=True)
                return json.loads(result.stdout)

            setting.write_text("en")
            self.assertEqual(render(bar), bar)
            english_lock = render(lock)
            for language in LANGUAGES:
                setting.write_text(language)
                labels = catalog(PLUGIN / "i18n/cli", language)
                widget = dict(bar["barWidget"], description=labels[bar["barWidget"]["description"]])
                self.assertEqual(render(bar), dict(bar, description=labels[bar["description"]], barWidget=widget))
                self.assertEqual(render(lock), dict(lock, name=labels[english_lock["name"]],
                                                   description=labels[english_lock["description"]]))

    def test_display_language_and_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, XDG_CONFIG_HOME=tmp, LANG="C.UTF-8")
            env.pop("OMARCHY_LANGUAGE_FILE", None)

            def run(*args, code=0):
                result = subprocess.run(args, capture_output=True, text=True, env=env)
                self.assertEqual(result.returncode, code, result.stderr)
                return result.stdout + result.stderr

            setting = Path(tmp) / "omarchy/language"
            setting.parent.mkdir()
            self.assertIn("Install or update", run(ROOT / "luna", "--help"))
            setting.write_text("zh-CN\n")
            self.assertIn("安装或更新", run(ROOT / "luna", "--help"))
            self.assertIn("缺少必需参数：{install,uninstall,cua,computer-use,doctor,update,rollback,component,widget,mcp,", run(ROOT / "luna", code=2))
            self.assertIn("缺少必需参数：{clamav,syncthing,veracrypt,age,age-keygen,age-inspect,ffmpeg,ghostscript,imagemagick,libheif,libreoffice,mole,image-host,cryptomator-cli,cryptomator}",
                          run(ROOT / "luna", "component", code=2))
            self.assertIn("需要一个参数", run(ROOT / "luna", "install", "--adopt-legacy", code=2))
            override = Path(tmp) / "override"
            env["OMARCHY_LANGUAGE_FILE"] = str(override)
            override.write_text("zh-TW\n")
            self.assertIn("解除安裝", run(ROOT / "luna", "--help"))
            self.assertIn("執行檔", run(ROOT / "luna", "cua", "--help"))
            self.assertIn("外掛程式", run("python3", "-B", PLUGIN / "luna_i18n.py", "Plugins"))
            self.assertIn("資料夾 {0}", run("python3", "-B", PLUGIN / "luna_i18n.py",
                                      "Kept user change at {0}", "資料夾 {0}"))
            for variant, locale in (("es", "es-MX"), ("es-AR", "es-MX"), ("es-419", "es-MX"),
                                    ("es_Latn_ES.UTF-8", "es-MX"), ("pt-AO", "pt"), ("pt_PT.UTF-8", "pt"),
                                    ("pt-Latn-BR", "pt-BR"), ("pt_BR.utf8", "pt-BR"), ("fr-CA", "fr")):
                override.write_text(variant)
                expected = catalog(PLUGIN / "i18n/cli", locale)["Plugins"]
                self.assertEqual(expected, run("python3", "-B", PLUGIN / "luna_i18n.py", "Plugins").strip())
            for raw in (b"da", b"../zh-CN", b"pt/../pt-BR", b"es-419.json", b"\xff", b""):
                override.write_bytes(raw)
                self.assertIn("Install or update", run(ROOT / "luna", "--help"))
