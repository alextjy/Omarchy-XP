"""Optional packages requested by the file manager, with per-package ownership."""
import base64
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from . import cryptomator, digest, run, tr
from .journal import Phase


packages = {
    "clamav": "clamav", "syncthing": "syncthing", "veracrypt": "veracrypt",
    "age": "age", "age-keygen": "age", "age-inspect": "age",
    "ffmpeg": "ffmpeg", "ghostscript": "ghostscript", "imagemagick": "imagemagick",
    "libheif": "libheif", "libreoffice": "libreoffice-fresh",
}
component_names = (*packages, "mole", "image-host", *cryptomator.releases)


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
        self.image_host = journal.state / "luna-image-host"

    def publish(self, info, key, release, destination):
        # Save the rollback record before the atomic rename.
        home = self.journal.home
        info[key] = {}
        for name, value in self.journal.snapshot([release]).items():
            path = destination / (home / name).relative_to(release)
            info[key][self.journal.relative(path)] = value
        self.journal.save(info)
        release.rename(destination)

    def install_image_host(self, info):
        root = self.image_host
        cli = Path("node_modules/piclist/bin/picgo")
        if os.access(root / cli, os.X_OK):
            return
        if root.exists() or root.is_symlink() or root.parent.resolve() != root.parent:
            raise RuntimeError(tr("Cannot replace existing files at {0}", root))
        if not shutil.which("npm"):
            self.ensure_packages(info, "npm")
        # Pin the upstream release and check its published npm integrity before unpacking.
        integrity = "cSipurFfI+HXVbxLqjSMlRnN4CjOcRxsxWJ1Xj4ro0IangiC5wlDicYOKox6Ng/Q2/xb89TRcTBfhPqJl3ZSAg=="
        with tempfile.TemporaryDirectory(dir=root.parent) as directory:
            archive = Path(directory) / "engine.tgz"
            run("curl", "-fsSL", "--retry", "2", "--max-time", "90", "-o", archive,
                "https://registry.npmjs.org/piclist/-/piclist-3.2.0.tgz")
            with archive.open("rb") as source:
                if hashlib.file_digest(source, "sha512").digest() != base64.b64decode(integrity):
                    raise RuntimeError(tr("Upload engine checksum mismatch"))
            release = Path(directory) / "engine"
            release.mkdir()
            run("npm", "install", "--prefix", release, "--ignore-scripts", "--no-fund", "--no-audit",
                "--no-package-lock", "--no-save", "--engine-strict", "--loglevel=error", archive,
                HOME=directory, TMPDIR=directory, NPM_CONFIG_CACHE=str(Path(directory) / "cache"))
            if not os.access(release / cli, os.X_OK):
                raise RuntimeError(tr("Upload engine executable missing"))
            self.publish(info, "image_host", release, root)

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
            self.publish(info, "mole", release, mole)

    def install(self, info, name):
        if info.get("phase") != Phase.INSTALLED:
            raise RuntimeError(tr("Finish installing Luna before adding components."))
        if name == "mole":
            self.install_mole(info)
            return
        if name == "image-host":
            self.install_image_host(info)
            return
        if name in cryptomator.releases:
            cryptomator.install(self.journal, info, name, user_path(self.journal.home))
            return
        target = packages[name]
        if target == "age" and shutil.which(name, path=user_path(self.journal.home)):
            return
        self.ensure_packages(info, target)

    def ensure_packages(self, info, *targets):
        before = installed_packages()
        missing = [name for name in targets if name not in before]
        if not missing:
            return
        database = Path(run("pacman-conf", "DBPath", capture=True).strip()) / "local"
        planned = run("pacman", "-Sp", "--needed", "--print-format", "%n", *missing, capture=True)
        additions = set(planned.splitlines())
        upgrades = additions & before.keys()
        if upgrades:
            names = ", ".join(sorted(upgrades))
            raise RuntimeError(tr("Update existing dependencies first: {0}", names))
        try:
            run("sudo", "pacman", "-S", "--needed", "--noconfirm", *missing)
        finally:
            # A post-install hook may fail after pacman has committed the files.
            installed = installed_packages()
            for package in additions & installed.keys():
                info.setdefault("packages", {})[package] = package_stamp(database, package, installed[package])
            self.journal.save(info)

    def uninstall(self, info):
        cryptomator.uninstall(self.journal, info)
        for key in ("mole", "image_host"):
            if key in info:
                self.journal.restore({"original": {}, "changes": info[key]})
        tracked = info.get("packages", {})
        if not tracked:
            return
        database = Path(run("pacman-conf", "DBPath", capture=True).strip()) / "local"
        installed = installed_packages()
        # Remove only our own unneeded packages, one dependency layer at a time.
        # Keep locally edited configuration at its original path.
        pending = set(tracked) & installed.keys()
        while pending:
            query = subprocess.run(("pacman", "-Qtq"), capture_output=True, text=True)
            # pacman returns 1 without a diagnostic if all packages are required.
            if query.returncode == 1 and not query.stdout and not query.stderr:
                break
            query.check_returncode()
            unneeded = set(query.stdout.splitlines())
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
