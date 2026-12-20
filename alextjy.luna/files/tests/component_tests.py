"""Exercise the installer with a private package database and simulated commands."""
import os
from pathlib import Path
import sys
import subprocess
import tempfile
import unittest
from unittest.mock import patch


sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from luna_installer import components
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


if __name__ == "__main__":
    unittest.main()
