"""Install the two upstream Linux applications, including their private Java runtimes."""
from dataclasses import dataclass
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

from . import digest, run, tr


@dataclass(frozen=True)
class Release:
    repository: str
    version: str
    executable: str
    # Architecture -> (upstream file suffix, SHA-256 from the GitHub release asset).
    assets: dict[str, tuple[str, str]]


releases = {
    "cryptomator-cli": Release("cli", "0.7.0", "cryptomator-cli", {
        "x86_64": ("linux-x64.zip", "843f9cfa0a147161464cb35e2e420849ea144a57e64e96fea35d7475389e3d5d"),
        "aarch64": ("linux-aarch64.zip", "760ccdb3866658ef92266709e45f062fc55764f7c5a8994b955a384b3bdf7b57"),
    }),
    "cryptomator": Release("cryptomator", "1.20.0", "Cryptomator", {
        "x86_64": ("x86_64.AppImage", "a36995f81234a2748b0636285cf726ae0fa2d8c07f34fe06ad4fb89d0b25db86"),
        "aarch64": ("aarch64.AppImage", "ba1292f18711774f9c64541707448146272e05b8e3a6316f7a6d1672bf220fbf"),
    }),
}


def available(home, name, paths):
    # A direct `luna component` invocation can also encounter a manual installation.
    paths = os.pathsep.join((paths, str(home / ".local/opt" / name / "bin"),
                             str(home / "Applications" / name / "bin"), f"/opt/{name}/bin"))
    if shutil.which(name, path=paths):
        return True
    if name == "cryptomator-cli":
        return False
    data = Path(os.environ.get("XDG_DATA_HOME") or home / ".local/share")
    app_id = "org.cryptomator.Cryptomator"
    exports = os.pathsep.join((paths, "/opt/Cryptomator/bin", str(data / "flatpak/exports/bin"),
                               "/var/lib/flatpak/exports/bin"))
    if any(shutil.which(command, path=exports)
           for command in ("Cryptomator", app_id, "Cryptomator.AppImage", "cryptomator.AppImage")):
        return True
    if shutil.which("flatpak", path=paths) and any(
            (base / "flatpak/app" / app_id / "current/active/metadata").is_file() for base in (data, Path("/var/lib"))):
        return True
    for directory in (home / "Applications", home / "AppImages", home / ".local/bin", data / "applications"):
        for image in directory.glob("*"):
            filename = image.name.lower()
            if (filename.startswith("cryptomator") and not filename.startswith("cryptomator-cli")
                    and filename.endswith(".appimage") and shutil.which(image)):
                return True
    return False


def extract_appimage(image, stage):
    subprocess.run([image, "--appimage-extract"], cwd=stage, stdout=subprocess.DEVNULL, check=True, timeout=90)
    return stage / "squashfs-root"


def unpack(stage, name, release):
    arch = platform.machine()
    if arch not in release.assets:
        raise RuntimeError(tr("No official {0} download for {1}.", name, arch))
    suffix, checksum = release.assets[arch]
    asset = f"{name}-{release.version}-{suffix}"
    url = f"https://github.com/cryptomator/{release.repository}/releases/download/{release.version}/{asset}"
    archive = stage / asset
    print(tr("Downloading {0}…", asset), flush=True)
    run("curl", "-q", "-fL", "--proto", "=https", "--retry", "2", "--connect-timeout", "15",
        "--max-time", "300", "--max-filesize", "100M", "-o", archive, url)
    if digest(archive) != checksum:
        raise RuntimeError(tr("Checksum mismatch for {0}.", asset))

    print(tr("Unpacking and checking {0}…", asset), flush=True)
    try:
        if name == "cryptomator-cli":
            # Preserve the executable bits on the launcher and the JVM helpers.
            run("bsdtar", "-xf", archive, "--no-same-owner", "-C", stage)
            root = stage / name
        else:
            # The upstream AppRun shell script splits vault names containing spaces.
            # Use the bundled native launcher directly, without mounting the AppImage.
            archive.chmod(0o700)
            root = extract_appimage(archive, stage)
        program = root / "bin" / release.executable
        if (program.resolve() != program or not program.is_file() or not os.access(program, os.X_OK)
                or not (root / "lib/runtime/lib/modules").is_file()):
            raise RuntimeError(tr("Missing launcher or runtime in {0}.", asset))
        # Even --version initializes the desktop logger. Keep its files in
        # staging. The JVM derives user.home from the account, independently of HOME.
        env = dict(os.environ, HOME=str(stage), JAVA_TOOL_OPTIONS="-Duser.home=. -Djava.io.tmpdir=. -XX:-UsePerfData")
        env.pop("_JAVA_OPTIONS", None)
        result = subprocess.run([program, "--version"], cwd=stage, env=env, capture_output=True,
                                text=True, check=True, timeout=30)
        if release.version not in result.stdout.split():
            raise RuntimeError(tr("Unexpected version in {0}.", asset))
    except subprocess.TimeoutExpired as error:
        raise RuntimeError(tr("Timed out checking {0}.", asset)) from error
    return root


def install(journal, info, name, paths):
    release = releases[name]
    destination = journal.state / ("luna-" + name)
    if available(journal.home, name, paths) or shutil.which(destination / "bin" / release.executable):
        return
    if destination.exists() or destination.is_symlink() or journal.directory.resolve() != journal.directory:
        raise RuntimeError(tr("Cannot replace existing files at {0}", destination))

    # Keep interrupted staging work inside the private installation record.
    with tempfile.TemporaryDirectory(dir=journal.directory) as directory:
        root = unpack(Path(directory), name, release)
        files = {}
        for relative, checksum in journal.snapshot([root]).items():
            path = journal.home / relative
            stat = path.lstat()
            files[str(path.relative_to(root))] = [checksum, stat.st_ino, stat.st_mode]
        # Persist ownership before the rename. A path created by another process
        # between the check and publication will have a different inode.
        info.setdefault("bundles", {})[name] = files
        journal.save(info)
        run("mv", "--no-copy", "--update=none-fail", "-T", "--", root, destination)


def uninstall(journal, info):
    for name, files in info.get("bundles", {}).items():
        if name not in releases:
            raise RuntimeError(tr("Invalid installation record for {0}", name))
        root = journal.state / ("luna-" + name)
        changes = {}
        for relative, (checksum, inode, mode) in files.items():
            if Path(relative).is_absolute() or ".." in Path(relative).parts:
                raise RuntimeError(tr("Invalid installation record for {0}", relative))
            path = root / relative
            if path.parent.resolve() != path.parent:
                continue
            try:
                stat = path.lstat()
            except (FileNotFoundError, NotADirectoryError):
                continue
            if (stat.st_ino, stat.st_mode) != (inode, mode):
                print(tr("Kept user change at {0}", path))
                continue
            changes[journal.relative(path)] = checksum
        journal.restore({"original": {}, "changes": changes})


if __name__ == "__main__":
    # Use an existing AppImage for a single session when the wrapper would
    # split the vault path or the machine cannot mount an AppImage via FUSE.
    with tempfile.TemporaryDirectory(prefix="luna-cryptomator-") as directory:
        root = extract_appimage(sys.argv[1], Path(directory))
        launcher = root / "bin/Cryptomator"
        if not launcher.is_file():
            launcher = root / "AppRun"
        sys.exit(subprocess.call([launcher, *sys.argv[2:]], cwd=root))
