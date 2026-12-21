"""Exercise the installer with a private package database and simulated commands."""
import os
from pathlib import Path
import sys
import subprocess
import tempfile
import unittest
from unittest.mock import Mock, patch


sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from luna_installer import components, cryptomator, lifecycle
from luna_installer.journal import Journal


class ComponentTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        self.journal = Journal(self.directory)
        self.journal.directory.mkdir(parents=True)
        self.manager = components.Components(self.journal)
        self.info = {"phase": "installed"}
        self.installed = {"existing": "1"}
        self.modified = set()
        self.altered_files = set()
        self.removed = []

    def pacman(self, args, **kwargs):
        output = ""
        if args == ("pacman", "-Q"):
            output = "".join(f"{key} {value}\n" for key, value in self.installed.items())
        elif args == ("pacman-conf", "DBPath"):
            output = str(self.directory)
        elif args[:2] == ("pacman", "-Sp"):
            output = f"dependency\n{args[-1]}\n"
        elif args[:-1] == ("sudo", "pacman", "-S", "--needed", "--noconfirm"):
            for name in (args[-1], "dependency", "unrelated"):
                self.installed[name] = "1"
                folder = self.directory / "local" / (name + "-1")
                folder.mkdir(parents=True)
                (folder / "desc").write_text(name)
            raise subprocess.CalledProcessError(1, args)  # Post-install hook failure.
        elif args == ("pacman", "-Qtq"):
            unused = set(self.installed)
            if unused.intersection(components.packages):
                unused.remove("dependency")
            output = "\n".join(unused)
        elif args[:2] == ("pacman", "-Qii"):
            output = "[modified]" if args[-1] in self.modified else "[unmodified]"
        elif args[:2] == ("pacman", "-Qkk"):
            if args[-1] in self.altered_files:
                raise subprocess.CalledProcessError(1, args)
        elif args[:5] == ("sudo", "pacman", "-R", "--noconfirm", "--"):
            for name in args[5:]:
                self.removed.append(name)
                del self.installed[name]
        else:
            self.fail(f"Unexpected command {args}")
        return subprocess.CompletedProcess(args, 0, output)

    def test_package_ownership_and_retry(self):
        with patch.object(subprocess, "run", self.pacman):
            with self.assertRaises(subprocess.CalledProcessError):
                self.manager.install(self.info, "clamav")
            saved = self.journal.load()
            self.assertEqual(set(saved["packages"]), {"clamav", "dependency"})
            self.manager.install(saved, "clamav")
            self.modified.add("clamav")
            self.manager.uninstall(saved)
            self.assertEqual(self.removed, [])
            self.modified.clear()
            self.manager.uninstall(saved)
            self.manager.uninstall(saved)
            self.assertEqual(self.removed, ["clamav", "dependency"])
            self.assertEqual(set(self.installed), {"existing", "unrelated"})

    def test_reinstalled_package(self):
        with patch.object(subprocess, "run", self.pacman):
            with self.assertRaises(subprocess.CalledProcessError):
                self.manager.install(self.info, "clamav")
            (self.directory / "local/clamav-1/desc").write_text("reinstalled")
            self.manager.uninstall(self.info)
            self.assertEqual(self.removed, [])

    def test_veracrypt_install_retry_and_user_owned_package(self):
        with patch.object(subprocess, "run", self.pacman):
            with self.assertRaises(subprocess.CalledProcessError):
                self.manager.install(self.info, "veracrypt")
            saved = self.journal.load()
            self.manager.install(saved, "veracrypt")
            self.manager.uninstall(saved)
            self.assertEqual(self.removed, ["veracrypt", "dependency"])
            self.installed["veracrypt"] = "2"
            fresh = {"phase": "installed"}
            self.manager.install(fresh, "veracrypt")
            self.manager.uninstall(fresh)
            self.assertEqual(self.installed["veracrypt"], "2")

    def test_age_tools_share_one_package(self):
        with patch.dict(os.environ, PATH=str(self.directory)), patch.object(subprocess, "run", self.pacman):
            with self.assertRaises(subprocess.CalledProcessError):
                self.manager.install(self.info, "age-keygen")
            saved = self.journal.load()
            self.assertEqual(set(saved["packages"]), {"age", "dependency"})
            self.manager.install(saved, "age")
            self.manager.install(saved, "age-inspect")
            self.altered_files.add("age")
            self.manager.uninstall(saved)
            self.assertEqual(self.removed, [])
            self.altered_files.clear()
            self.manager.uninstall(saved)
            self.assertEqual(self.removed, ["age", "dependency"])
            self.installed["age"] = "2"
            fresh = {"phase": "installed"}
            self.manager.install(fresh, "age-keygen")
            self.manager.uninstall(fresh)
            self.assertEqual(self.installed["age"], "2")

    def test_age_inspect_missing_with_standalone_age(self):
        standalone = self.directory / "age"
        standalone.write_text("user copy")
        standalone.chmod(0o700)
        with patch.dict(os.environ, PATH=str(self.directory)), patch.object(subprocess, "run", self.pacman):
            self.manager.install(self.info, "age")
            self.assertNotIn("packages", self.info)
            with self.assertRaises(subprocess.CalledProcessError):
                self.manager.install(self.info, "age-inspect")
            saved = self.journal.load()
            self.assertEqual(set(saved["packages"]), {"age", "dependency"})
            self.manager.uninstall(saved)
            self.assertEqual(self.removed, ["age", "dependency"])
            self.assertEqual(standalone.read_text(), "user copy")

    def test_reuse_existing_commands_flatpak_and_appimage(self):
        data = self.directory / "data"
        with patch.dict(os.environ, PATH=str(self.directory), XDG_DATA_HOME=str(data)), \
                patch.object(subprocess, "run", side_effect=AssertionError("unexpected installation")):
            for name, path in [
                ("age", self.directory / "age"),
                ("age-keygen", self.directory / ".local/bin/age-keygen"),
                ("age-inspect", self.directory / ".local/bin/age-inspect"),
                ("cryptomator-cli", self.directory / "cryptomator-cli"),
                ("cryptomator", self.directory / "cryptomator"),
                ("cryptomator", data / "flatpak/exports/bin/org.cryptomator.Cryptomator"),
                ("cryptomator", self.directory / "Applications/Cryptomator-1.20.0-x86_64.AppImage"),
            ]:
                path.parent.mkdir(exist_ok=True, parents=True)
                path.touch(mode=0o700)
                self.manager.install(self.info, name)
                self.manager.uninstall(self.info)
                self.assertEqual(self.info, {"phase": "installed"})
                self.assertTrue(path.is_file())
                path.unlink()

    def test_unverified_download_never_runs(self):
        def corrupt(*args):
            self.assertEqual(args[0], "curl")
            Path(args[-2]).write_bytes(b"bad payload")

        with patch.object(cryptomator, "available", return_value=False), \
                patch.object(cryptomator, "run", side_effect=corrupt), \
                patch.object(subprocess, "run", side_effect=AssertionError("unverified program")):
            for name in cryptomator.releases:
                with self.assertRaisesRegex(RuntimeError, "Checksum mismatch"):
                    self.manager.install(self.info, name)
                self.assertFalse((self.journal.state / ("luna-" + name)).exists())
                self.assertEqual(list(self.journal.directory.iterdir()), [])

    def test_broken_runtime_and_unmanaged_destination_stop_publication(self):
        name = "cryptomator-cli"
        release = cryptomator.releases[name]
        target = self.journal.state / ("luna-" + name)

        def missing_runtime(*args):
            if args[0] == "bsdtar":
                self.assertIn("--no-same-owner", args)
                root = self.stage_bundle(args[-1], name, release)
                (root / "lib/runtime/lib/modules").unlink()
            else:
                self.assertEqual(args[0], "curl")

        with patch.object(cryptomator, "available", return_value=False), \
                patch.object(cryptomator, "digest", return_value=release.assets["x86_64"][1]), \
                patch.object(cryptomator.platform, "machine", return_value="x86_64"), \
                patch.object(cryptomator, "run", side_effect=missing_runtime):
            with self.assertRaisesRegex(RuntimeError, "Missing launcher or runtime"):
                self.manager.install(self.info, name)
            self.assertFalse(target.exists())
            target.mkdir()
            (target / "notes").write_text("mine")
            with self.assertRaisesRegex(RuntimeError, "Cannot replace"):
                self.manager.install(self.info, name)
            self.manager.uninstall(self.info)
            self.assertEqual((target / "notes").read_text(), "mine")
            self.assertNotIn("bundles", self.info)

    @staticmethod
    def stage_bundle(stage, name, release):
        root = stage / name
        (root / "bin").mkdir(parents=True)
        (root / "bin" / release.executable).touch(mode=0o700)
        (root / "lib/runtime/lib").mkdir(parents=True)
        (root / "lib/runtime/lib/modules").write_text("original")
        (root / "LICENSE.txt").write_text("license")
        return root

    def test_bundles_survive_upgrade_and_rollback_and_keep_user_changes(self):
        self.info.update(version="1", changes={}, original={})
        upgrade = Journal(self.directory, upgrade=True)
        upgrade.prepare()
        applied = upgrade.begin([], self.directory / "shell.json", self.info, version="2")
        with patch.object(cryptomator, "available", return_value=False), \
                patch.object(cryptomator, "unpack", side_effect=self.stage_bundle) as unpack:
            self.manager.install(self.info, "cryptomator-cli")
            self.journal.commit_upgrade(self.info, upgrade, applied)
            self.manager.install(self.info, "cryptomator")
            self.manager.install(self.journal.load(), "cryptomator-cli")
            self.assertEqual(unpack.call_count, 2)
        lifecycle.rollback(Mock(), self.journal, self.journal.load())
        saved = self.journal.load()
        self.assertEqual(set(saved["bundles"]), set(cryptomator.releases))
        cli = self.journal.state / "luna-cryptomator-cli"
        desktop = self.journal.state / "luna-cryptomator"
        (cli / "lib/runtime/lib/modules").write_text("local edit")
        (cli / "bin/cryptomator-cli").chmod(0o600)
        replacement = self.directory / "replacement"
        replacement.write_text("license")
        replacement.replace(cli / "LICENSE.txt")
        self.manager.uninstall(saved)
        self.manager.uninstall(saved)
        self.assertFalse(desktop.exists())
        self.assertEqual((cli / "lib/runtime/lib/modules").read_text(), "local edit")
        self.assertTrue((cli / "bin/cryptomator-cli").exists())
        self.assertTrue((cli / "LICENSE.txt").is_file())

    def test_bundle_interrupted_publication_and_redirected_directory(self):
        target = self.journal.state / "luna-cryptomator-cli"
        with patch.object(cryptomator, "available", return_value=False), \
                patch.object(cryptomator, "unpack", side_effect=self.stage_bundle):
            with patch.object(cryptomator, "run", side_effect=KeyboardInterrupt), self.assertRaises(KeyboardInterrupt):
                self.manager.install(self.info, "cryptomator-cli")
            self.assertFalse(target.exists())
            self.manager.install(self.journal.load(), "cryptomator-cli")
            owned = self.directory / "moved"
            target.rename(owned)
            target.symlink_to(owned, target_is_directory=True)
            self.manager.uninstall(self.journal.load())
            self.assertTrue(target.is_symlink())
            self.assertTrue((owned / "bin/cryptomator-cli").is_file())
    def test_empty_unneeded_list_keeps_dependencies_but_query_errors_stop_removal(self):
        def required(args, **kwargs):
            if args == ("pacman", "-Qtq"):
                result = subprocess.CompletedProcess(args, 1, "", error)
                if kwargs.get("check"):
                    result.check_returncode()
                return result
            return self.pacman(args, **kwargs)

        with patch.object(subprocess, "run", required):
            with self.assertRaises(subprocess.CalledProcessError):
                self.manager.install(self.info, "clamav")
            error = "error: could not open database"
            with self.assertRaises(subprocess.CalledProcessError):
                self.manager.uninstall(self.info)
            error = ""
            self.manager.uninstall(self.info)
            self.assertEqual(self.removed, [])

    def test_mole_keeps_local_edits(self):
        def installer(args, env, **kwargs):
            if args[0] == "curl":
                Path(args[-2]).write_text("installer")
            else:
                self.assertEqual(args[0], "bash")
                release = Path(env["XDG_DATA_HOME"]) / "mole"
                release.mkdir()
                (release / "mole").touch(mode=0o700)
                (release / "VERSION").write_text("installed")
            return subprocess.CompletedProcess(args, 0, "")

        with patch.dict(os.environ, PATH=str(self.directory)), patch.object(subprocess, "run", installer):
            with self.assertRaisesRegex(RuntimeError, "checksum mismatch"):
                self.manager.install(self.info, "mole")
            self.assertFalse(self.manager.mole.exists())
            original_digest = components.digest
            checksum = "f4051a305414cebf9d9cb9931a5b9cba3967f6afff04e3b4632c317b03059aa2"
            with patch.object(components, "digest", lambda p: checksum if p.name == "install.sh" else original_digest(p)):
                self.manager.install(self.info, "mole")
        release = self.manager.mole
        (release / "VERSION").write_text("local edit")
        self.manager.uninstall(self.journal.load())
        self.assertFalse((release / "mole").exists())
        self.assertEqual((release / "VERSION").read_text(), "local edit")

    def test_image_host_checks_download_and_preserves_edits(self):
        def install(*args, **env):
            if args[0] == "curl":
                Path(args[-2]).write_bytes(b"archive")
                return
            self.assertEqual(args[0], "npm")
            self.assertIn("--ignore-scripts", args)
            stage = Path(args[args.index("--prefix") + 1])
            cli = stage / "node_modules/piclist/bin/picgo"
            cli.parent.mkdir(parents=True)
            cli.touch(mode=0o700)
            (stage / "VERSION").write_text("installed")

        root = self.manager.image_host
        with patch.object(components.shutil, "which", return_value="/usr/bin/npm"), \
                patch.object(components, "run", side_effect=install) as run:
            with self.assertRaisesRegex(RuntimeError, "checksum mismatch"):
                self.manager.install(self.info, "image-host")
            self.assertFalse(root.exists())
            digest = components.hashlib.sha512(b"archive").digest()
            with patch.object(components.base64, "b64decode", return_value=digest):
                self.manager.install(self.info, "image-host")
            saved = self.journal.load()
            self.manager.install(saved, "image-host")
            self.assertEqual(run.call_count, 3)
            (root / "VERSION").write_text("local edit")
            self.manager.uninstall(saved)
            self.manager.uninstall(saved)
            self.assertFalse((root / "node_modules").exists())
            self.assertEqual((root / "VERSION").read_text(), "local edit")
            with self.assertRaisesRegex(RuntimeError, "Cannot replace"):
                self.manager.install(self.info, "image-host")


if __name__ == "__main__":
    unittest.main()
