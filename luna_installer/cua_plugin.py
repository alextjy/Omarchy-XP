"""Build the unmodified Cua input module in XP's private installation directory."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

from . import digest, tr


SOURCE = "cua-hyprland-plugin-0.73.7-fb3fb6b9a05ac64c9a3775e226814aab2718a0c9"
SOURCE_URL = f"https://github.com/trycua/cua/releases/download/cua-driver-rs-v0.73.7/{SOURCE}.tar.gz"
SOURCE_SHA256 = "19081c561650d38862fa10b7a11259f6423b720909970e0c2641b09a5a1c2446"
LOADER = Path("/usr/bin/cua-hyprland-plugin-load")
COMPOSITOR = Path("/usr/bin/Hyprland")


def check_running_compositor(pid):
    # A package transaction can replace either the executable or one of its
    # libraries while the old compositor keeps running until logout.
    process = Path("/proc") / str(pid)
    if isinstance(pid, int) and pid > 0 and (process / "exe").samefile(COMPOSITOR):
        for line in (process / "maps").read_text(errors="replace").splitlines():
            fields = line.split(maxsplit=5)
            if (len(fields) == 6 and fields[1] == "r-xp" and fields[5].endswith(" (deleted)")
                    and not fields[5].startswith("/memfd:")):
                break
        else:
            return
    raise RuntimeError(tr("Hyprland or its libraries changed. Sign in again to restore Cua input."))


def build_identity():
    # Include package revisions. The same Hyprland version can be repackaged
    # against a different runtime without changing the pkg-config version.
    packages = subprocess.check_output([
        "/usr/bin/pacman", "-Q", "hyprland", "aquamarine", "hyprcursor", "hyprgraphics",
        "hyprlang", "hyprutils", "glibc", "libgcc", "libstdc++", "gcc", "libxkbcommon", "wayland"
    ])
    fingerprint = hashlib.sha256(packages)
    fingerprint.update(SOURCE_SHA256.encode())
    fingerprint.update(Path("/usr/include/hyprland/src/version.h").read_bytes())
    with COMPOSITOR.open("rb") as binary:
        fingerprint.update(hashlib.file_digest(binary, "sha256").digest())
    return fingerprint.hexdigest()


def build_plugin(directory, *, prepare_only=False):
    cache = directory / "cua-plugin"
    if cache.resolve() != cache:
        raise RuntimeError(tr("Redirected installation path at {0}", cache))
    archive = cache / (SOURCE + ".tar.gz")
    if prepare_only and not archive.exists():
        return
    cache.mkdir(mode=0o700, exist_ok=True)
    identity = build_identity()
    module = cache / (identity + ".so")
    record = module.with_suffix(".sha256")
    if record.is_file() and not record.is_symlink() and module.is_file() and not module.is_symlink():
        if record.read_bytes() == digest(module).encode():
            return module

    with tempfile.TemporaryDirectory(dir=cache) as stage:
        work = Path(stage)
        if digest(archive) != SOURCE_SHA256:
            download = work / "source.tar.gz"
            subprocess.run(["/usr/bin/curl", "-q", "-fsSL", "--proto", "=https", "--max-time", "90",
                            "-o", download, SOURCE_URL], check=True)
            if digest(download) != SOURCE_SHA256:
                raise RuntimeError(tr("Cua plugin source verification failed."))
            os.replace(download, archive)
        with tarfile.open(archive, "r:gz") as sources:
            sources.extractall(work, filter="data")
        # Match the system compiler and headers, including when launched from
        # a terminal with a different development toolchain on PATH.
        build = work / "build"
        env = {"PATH": "/usr/bin", "HOME": stage, "TMPDIR": stage, "LANG": "C.UTF-8"}
        generator = "Ninja" if shutil.which("ninja", path=env["PATH"]) else "Unix Makefiles"
        subprocess.run(["cmake", "-S", work / SOURCE, "-B", build, "-G", generator,
                        "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_TESTING=OFF",
                        "-DCUA_HYPRLAND_INPUT=ON"], check=True, env=env)
        subprocess.run(["cmake", "--build", build, "--target", "cua_hyprland_plugin",
                        "--parallel", "2"], check=True, env=env)
        if identity != build_identity():
            raise RuntimeError(tr("Hyprland or its libraries changed. Sign in again to restore Cua input."))
        artifact = build / "cua-hyprland-plugin.so"
        checksum = work / "checksum"
        checksum.write_text(digest(artifact))
        os.replace(artifact, module)
        os.replace(checksum, record)
    return module
