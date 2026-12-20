"""Optional packages requested by the file manager, with per-package ownership."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from . import cryptomator, digest, run, tr


packages = {
    "clamav": "clamav", "syncthing": "syncthing", "veracrypt": "veracrypt",
    "age": "age", "age-keygen": "age", "age-inspect": "age",
}
component_names = (*packages, "mole", *cryptomator.releases)


def package_stamp(database, name, version):
    # The local descriptor includes the install date and the install reason.
    # Reinstalling the same version also replaces the descriptor.
    desc = database / f"{name}-{version}" / "desc"
    return [version, desc.stat().st_mtime_ns, digest(desc)]


def installed_packages():
    return dict(line.split(" ", 1) for line in run("pacman", "-Q", capture=True).splitlines())


def user_path(home):
    return os.pathsep.join((*os.get_exec_path(), str(home / ".local/bin"), str(home / "bin")))


class Components:
    def __init__(self, journal):
        self.journal = journal
        self.mole = journal.state / "luna-mole"

    def install_mole(self, info):
        mole = self.mole
        home = self.journal.home
        state = self.journal.state
        paths = os.pathsep.join((user_path(home), str(mole)))
        if any(shutil.which(command, path=paths) for command in ("mole", "mo")):
            return
        if mole.exists() or mole.is_symlink() or state.resolve() != state:
            raise RuntimeError(tr("Cannot replace existing files at {0}", mole))
        # Run the verified Linux installer in a staging directory. Only publish
        # its standalone release, leaving the user's bin and appfiles alone.
        revision = "9be77d00a92b64b6aa88a9a92f6e5584bbeb064c"
        checksum = "f4051a305414cebf9d9cb9931a5b9cba3967f6afff04e3b4632c317b03059aa2"
        with tempfile.TemporaryDirectory(dir=state) as directory:
            stage = Path(directory)
            installer = stage / "install.sh"
            run("curl", "-fsSL", "--retry", "2", "--max-time", "60", "-o", installer,
                f"https://raw.githubusercontent.com/tw93/Mole/{revision}/install.sh")
            if digest(installer) != checksum:
                raise RuntimeError(tr("Mole installer checksum mismatch"))
            run("bash", installer, HOME=directory, XDG_DATA_HOME=directory)
            release = stage / "mole"
            if not os.access(release / "mole", os.X_OK):
                raise RuntimeError(tr("Mole executable missing"))
            # Write the rollback record before the atomic rename.
            info["mole"] = {}
            for name, value in self.journal.snapshot([release]).items():
                destination = mole / (home / name).relative_to(release)
                info["mole"][str(destination.relative_to(home))] = value
            self.journal.save(info)
            release.rename(mole)

    def install(self, info, name):
        if info.get("phase") != "installed":
            raise RuntimeError(tr("Finish installing Luna before adding components."))
        if name == "mole":
            self.install_mole(info)
            return
        if name in cryptomator.releases:
            cryptomator.install(self.journal, info, name, user_path(self.journal.home))
            return
        target = packages[name]
        if target == "age" and shutil.which(name, path=user_path(self.journal.home)):
            return
        before = installed_packages()
        if target in before:
            return
        database = Path(run("pacman-conf", "DBPath", capture=True).strip()) / "local"
        planned = run("pacman", "-Sp", "--needed", "--print-format", "%n", target, capture=True)
        additions = set(planned.splitlines())
        upgrades = additions & before.keys()
        if upgrades:
            names = ", ".join(sorted(upgrades))
            raise RuntimeError(tr("Update existing dependencies first: {0}", names))
        try:
            run("sudo", "pacman", "-S", "--needed", "--noconfirm", target)
        finally:
            # A post-install hook may fail after pacman has committed the files.
            installed = installed_packages()
            for package in additions & installed.keys():
                info.setdefault("packages", {})[package] = package_stamp(database, package, installed[package])
            self.journal.save(info)

    def uninstall(self, info):
        cryptomator.uninstall(self.journal, info)
        if "mole" in info:
            self.journal.restore({"original": {}, "changes": info["mole"]})
        tracked = info.get("packages", {})
        if not tracked:
            return
        database = Path(run("pacman-conf", "DBPath", capture=True).strip()) / "local"
        installed = installed_packages()
        # Remove only our own unneeded packages, one dependency layer at a time.
        # Keep locally edited configuration at its original path.
        pending = set(tracked) & installed.keys()
        while pending:
            unneeded = set(run("pacman", "-Qtq", capture=True).splitlines())
            remove = []
            for name in sorted(pending & unneeded):
                if package_stamp(database, name, installed[name]) != tracked[name]:
                    continue
                details = run("pacman", "-Qii", "--", name, capture=True, LC_ALL="C")
                if "[modified]" in details:
                    continue
                # -Qii only covers backup files. Also keep packages whose
                # executables or other files have been replaced in place.
                try:
                    run("pacman", "-Qkk", "--", name, capture=True)
                except subprocess.CalledProcessError:
                    continue
                remove.append(name)
            if not remove:
                break
            run("sudo", "pacman", "-R", "--noconfirm", "--", *remove)
            pending.difference_update(remove)
        for name in sorted(pending):
            print(tr("Kept changed or required package {0}", name))
