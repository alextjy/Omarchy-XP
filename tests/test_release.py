"""Exercise the public bootstrap and update command without contacting GitHub."""
import fcntl
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
import time
import unittest
from unittest.mock import patch

from luna_installer.desktop import Desktop
from luna_installer.releases import verify_update

ROOT = Path(__file__).resolve().parents[1]


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.env = dict(os.environ, TMPDIR=scratch.name, HOME=scratch.name,
                        XDG_CONFIG_HOME=str(self.root / ".config"), XDG_RUNTIME_DIR=scratch.name,
                        PATH=scratch.name + os.pathsep + os.environ["PATH"])
        self.report = self.root / "alextjy.luna-release.json"
        self.feed("1.6.0-rc.2")
        command = self.root / "curl"
        command.write_text("""#!/bin/bash
set -eu
while [[ $1 != -o ]]; do shift; done
url=${!#}
case ${url##*/} in
  latest) echo -n "${url%/latest}${TEST_REDIRECT:-}" ;;
  *) cp "$HOME/${url##*/}" "$2" ;;
esac
""")
        command.chmod(0o755)

    def feed(self, *versions):
        tags = "".join('<entry><link href="https://github.com/alextjy/Omarchy-XP/releases/tag/v'
                       + version + '"/></entry>' for version in versions)
        (self.root / "releases.atom").write_text('<feed xmlns="http://www.w3.org/2005/Atom">' + tags + "</feed>")

    def prepare_session(self):
        config = self.root / ".config/omarchy"
        (config / "themes/omarchy-xp").mkdir(parents=True)
        state = self.root / ".local/state/omarchy"
        (state / "current").mkdir(parents=True)
        (state / "current/theme.name").write_text("omarchy-xp")
        (state / "luna-install").mkdir()
        current = (ROOT / "VERSION").read_text().strip()
        (state / "luna-install/changes.json").write_text(json.dumps({"phase": "installed", "version": current}))
        self.settings = config / "luna-settings.json"
        self.settings.write_text('{"themeUpdateMinutes":60,"themeAutoInstall":true}')
        shell = self.root / "omarchy-shell"
        shell.write_text('#!/bin/bash\necho "${TEST_LOCKED:-false}"\n')
        shell.chmod(0o755)
        notify = self.root / "omarchy-notification-send"
        notify.write_text("#!/bin/bash\nexit 0\n")
        notify.chmod(0o755)
        self.package("9.0.0")
        self.env["TEST_REDIRECT"] = "/tag/v9.0.0"

    def package(self, version, extra=None):
        name = "omarchy-xp-" + version
        path = self.root / (name + ".tar.gz")
        files = {name + "/VERSION": version,
                 name + "/luna": ('import os, sys\nprint("received", *sys.argv[1:])\n'
                                 'print("from", os.getenv("LUNA_UPDATE_FROM"))')}
        if extra:
            files[extra] = "unexpected"
        with tarfile.open(path, "w:gz") as archive:
            for filename, text in files.items():
                member = tarfile.TarInfo(filename)
                member.size = len(text)
                archive.addfile(member, io.BytesIO(text.encode()))
        checksum = hashlib.sha256(path.read_bytes()).hexdigest()
        (self.root / "SHA256SUMS").write_text(f"{checksum}  {path.name}\n")
        return path

    def invoke(self, *command):
        result = subprocess.run(command, capture_output=True, text=True, env=self.env)
        self.assertFalse(any(path.is_dir() for path in self.root.glob("omarchy-xp-*")))
        return result

    def test_default_and_explicit_update(self):
        self.package("1.6.0-rc.2")
        result = self.invoke("bash", ROOT / "install.sh", "--desktop-only")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("received install --desktop-only", result.stdout)
        self.package("1.7.0")
        self.env["TEST_REDIRECT"] = "/tag/v1.7.0"
        self.assertIn("1.7.0", self.invoke(ROOT / "luna", "update").stdout)
        self.env["TEST_REDIRECT"] = "/unexpected"
        self.assertNotEqual(self.invoke(ROOT / "luna", "update").returncode, 0)
        result = self.invoke(ROOT / "luna", "update", "--version", "v1.7.0", "--non-interactive")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("received install --non-interactive", result.stdout)

    def test_default_update_never_downgrades_or_reinstalls(self):
        current = (ROOT / "VERSION").read_text().strip()
        for offered in ("1.6.0-rc.2", current):
            with self.subTest(offered=offered):
                self.package(offered)
                self.env["TEST_REDIRECT"] = "/tag/v" + offered
                result = self.invoke(ROOT / "luna", "update")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.strip(), current)
        self.package("1.6.0-rc.2")
        result = self.invoke(ROOT / "luna", "update", "--version", "1.6.0-rc.2")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("received install", result.stdout)

    def test_checkout_respects_installed_version_and_channel(self):
        self.prepare_session()
        journal = self.root / ".local/state/omarchy/luna-install/changes.json"
        journal.write_text(json.dumps({"phase": "installed", "version": "8.0.0"}))
        for offered in ("7.0.0", "9.0.0-rc.1"):
            with self.subTest(offered=offered):
                self.env["TEST_REDIRECT"] = "/tag/v" + offered
                for options in (("--check",), ()):
                    result = self.invoke(ROOT / "luna", "update", *options)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(result.stdout.strip(), "8.0.0")

    def test_default_update_pins_the_offer_and_forwards_options(self):
        self.prepare_session()
        result = self.invoke(ROOT / "luna", "update", "--desktop-only", "--non-interactive")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("received install --desktop-only --non-interactive", result.stdout)
        self.assertIn("from " + (ROOT / "VERSION").read_text().strip(), result.stdout)

    def test_install_lock_rechecks_the_version_even_for_terminal_updates(self):
        desktop = Desktop(ROOT, self.root)
        with patch.dict(os.environ, {"LUNA_UPDATE_FROM": "1.6.0"}, clear=True):
            verify_update(desktop, {"version": "1.6.0"})
            with self.assertRaises(RuntimeError):
                verify_update(desktop, {"version": "2.0.0"})
            with self.assertRaises(RuntimeError):
                verify_update(desktop, {})
            os.environ["LUNA_UPDATE_FROM"] = ""
            verify_update(desktop, {})
            with self.assertRaises(RuntimeError):
                verify_update(desktop, {"version": "1.6.0"})
            self.prepare_session()
            os.environ.update(self.env, LUNA_UPDATE_FROM="1.6.0", LUNA_UPDATE_AUTO="1")
            self.settings.write_text("{}")
            with self.assertRaises(RuntimeError):
                verify_update(desktop, {"version": "1.6.0"})
            os.environ["LUNA_UPDATE_AUTO"] = "0"
            verify_update(desktop, {"version": "1.6.0"})
            os.environ["LUNA_UPDATE_FROM"] = ""
            verify_update(desktop, {"ready": True})
            with self.assertRaises(RuntimeError):
                verify_update(desktop, {})
            os.environ["LUNA_UPDATE_FROM"] = "1.6.0"
            (desktop.state / "current/theme.name").write_text("stock")
            with self.assertRaises(RuntimeError):
                verify_update(desktop, {"version": "1.6.0"})

    def test_bootstrap_uses_the_session_language_before_extraction(self):
        self.package("1.6.0-rc.2")
        language = self.root / "language"
        self.env["OMARCHY_LANGUAGE_FILE"] = str(language)
        for locale, expected in (("pt_BR.UTF-8", "Baixando"), ("pt-AO", "A transferir"),
                                 ("es-419", "Descargando"), ("zh-TW", "正在下載"),
                                 ("unknown", "Downloading")):
            with self.subTest(locale=locale):
                language.write_text(locale)
                result = self.invoke("bash", ROOT / "install.sh", "--desktop-only")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertTrue(result.stdout.startswith(expected), result.stdout)

    def test_only_published_newer_versions(self):
        self.feed("1.6.0-rc.9", "2.0.0-alpha.1", "1.6.0-rc.10")
        for installed, expected in (("1.6.0-rc.2", "1.6.0-rc.10"), ("1.6.0", "1.6.0"), ("1.5.0", "1.5.0")):
            result = self.invoke(ROOT / "install.sh", "--check", installed)
            self.assertEqual(result.stdout.strip(), expected, result.stderr)
        self.env["TEST_REDIRECT"] = "/tag/v1.6.0"
        self.assertEqual(self.invoke(ROOT / "install.sh", "--check", "1.6.0-rc.9").stdout.strip(), "1.6.0")
        self.env["TEST_REDIRECT"] = "/tag/v1.6.0/invalid"
        self.assertNotEqual(self.invoke(ROOT / "luna", "update", "--check").returncode, 0)
        self.assertEqual(json.loads(self.report.read_text())["status"], "failed")

    def test_check_then_manual_install_rechecks_the_offer(self):
        self.prepare_session()
        result = self.invoke(ROOT / "luna", "update", "--check")
        self.assertEqual(result.stdout.strip(), "9.0.0", result.stderr)
        self.assertEqual(json.loads(self.report.read_text())["status"], "available")
        self.env["TEST_REDIRECT"] = "/tag/v9.1.0"
        self.assertNotEqual(self.invoke(ROOT / "luna", "update", "--apply").returncode, 0)
        self.env["TEST_REDIRECT"] = "/tag/v9.0.0"
        self.invoke(ROOT / "luna", "update", "--check")
        result = self.invoke(ROOT / "luna", "update", "--apply")
        self.assertIn("received install --desktop-only", result.stdout, result.stderr)

    def test_taskbar_can_update_an_installed_legacy_record_without_version(self):
        self.prepare_session()
        journal = self.root / ".local/state/omarchy/luna-install/changes.json"
        journal.write_text('{"ready":true}')
        for mode in ("--apply", "--scheduled"):
            with self.subTest(mode=mode):
                self.report.unlink(missing_ok=True)
                if mode == "--apply":
                    check = self.invoke(ROOT / "luna", "update", "--check")
                    self.assertEqual(check.stdout.strip(), "9.0.0", check.stderr)
                result = self.invoke(ROOT / "luna", "update", mode)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn("received install --desktop-only", result.stdout)
                self.assertIn("from \n", result.stdout)

    def test_concurrent_explicit_update_reports_busy_without_replacing_report(self):
        self.prepare_session()
        self.invoke(ROOT / "luna", "update", "--check")
        before = self.report.read_bytes()
        with self.report.with_suffix(".lock").open("a") as guard:
            fcntl.flock(guard, fcntl.LOCK_EX)
            for mode in ("--check", "--apply", "--scheduled"):
                with self.subTest(mode=mode):
                    result = self.invoke(ROOT / "luna", "update", mode)
                    self.assertEqual(result.returncode, 0 if mode == "--scheduled" else 1)
                    self.assertNotIn("received", result.stdout)
                    self.assertEqual(self.report.read_bytes(), before)

    def test_schedule_respects_lock_preference_and_last_check(self):
        self.prepare_session()
        command = (ROOT / "luna", "update", "--scheduled")
        self.env["TEST_LOCKED"] = "true"
        self.assertEqual(self.invoke(*command).returncode, 0)
        self.assertFalse(self.report.exists())
        self.env["TEST_LOCKED"] = "false"
        self.settings.write_text('{"themeUpdateMinutes":0,"themeAutoInstall":true}')
        self.assertEqual(self.invoke(*command).returncode, 0)
        self.assertFalse(self.report.exists())
        self.settings.write_text('{"themeUpdateMinutes":60,"themeAutoInstall":false}')
        self.assertNotIn("received", self.invoke(*command).stdout)
        self.assertEqual(json.loads(self.report.read_text())["status"], "available")
        self.settings.write_text('{"themeUpdateMinutes":60,"themeAutoInstall":true}')
        self.assertNotIn("received", self.invoke(*command).stdout)
        self.report.write_text("invalid")
        result = self.invoke(*command)
        self.assertIn("received install --desktop-only --non-interactive", result.stdout, result.stderr)
        self.assertEqual(json.loads(self.report.read_text())["status"], "current")

    def test_invalid_session_report_does_not_delay_a_scheduled_check(self):
        self.prepare_session()
        self.settings.write_text('{"themeUpdateMinutes":60,"themeAutoInstall":false}')
        current = (ROOT / "VERSION").read_text().strip()
        now = int(time.time() * 1000)
        for invalid in ({"status": "available"}, {"status": "available", "latest": ["9.0.0"]},
                        {"status": "unknown"}, {"checkedAt": str(now)},
                        {"checkedAt": now + 86400000}):
            with self.subTest(invalid=invalid):
                stale = {"current": current, "checkedAt": now, "status": "current"} | invalid
                self.report.write_text(json.dumps(stale))
                result = self.invoke(ROOT / "luna", "update", "--scheduled")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertNotIn("received", result.stdout)
                self.assertEqual(json.loads(self.report.read_text()).get("latest"), "9.0.0")

    def test_failed_download_corruption_and_traversal_stop_before_install(self):
        for case in ("missing", "corrupt", "traversal"):
            with self.subTest(case=case):
                if case == "corrupt":
                    self.package("1.7.0").write_bytes(b"partial")
                if case == "traversal":
                    self.package("1.7.0", "omarchy-xp-1.7.0/../../escaped")
                result = self.invoke(ROOT / "luna", "update", "--version", "1.7.0")
                self.assertNotEqual(result.returncode, 0)
                self.assertNotIn("received", result.stdout)
                self.assertFalse((self.root / "escaped").exists())
