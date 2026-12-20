#!/usr/bin/env bash
# Keep the whole bootstrap in one command so a truncated pipe cannot install.
set -eu
install_luna_release() {
python3 -B - "$@" <<'PY'
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile

repo = "alextjy/Omarchy-XP"
language_file = Path(os.environ.get("OMARCHY_LANGUAGE_FILE") or
                     Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config") / "omarchy/language")
try:
    language = language_file.read_text().strip()
except (OSError, UnicodeError):
    language = "en"


def message(en, cn, tw):
    return {"zh-CN": cn, "zh-TW": tw}.get(language, en)


def fetch(url, target, *, latest=False):
    status = subprocess.check_output([
        "curl", "-sSL", "--proto", "=https", "--proto-redir", "=https", "--retry", "3",
        "--connect-timeout", "15", "--max-time", "300", "-w", "%{http_code}", "-o", target, url
    ], text=True)
    if latest and status == "404":
        return False
    if status != "200":
        raise ValueError(f"HTTP {status} {url}")
    return True


def install(directory):
    parser = argparse.ArgumentParser(prog="install.sh", allow_abbrev=False)
    parser.add_argument("--version")
    parser.add_argument("--desktop-only", action="store_true")
    parser.add_argument("--non-interactive", action="store_true")
    args = parser.parse_args()
    version = args.version
    if version is None:
        metadata = directory / "latest.json"
        if fetch(f"https://api.github.com/repos/{repo}/releases/latest", metadata, latest=True):
            version = json.loads(metadata.read_text())["tag_name"]
        else:
            version = "1.6.0-rc.1"
    version = version.removeprefix("v")
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-rc\.[0-9]+)?", version):
        raise ValueError(message("Invalid version", "版本号无效", "版本號無效"))
    print(message("Downloading Omarchy XP", "正在下载 Omarchy XP", "正在下載 Omarchy XP"), version, flush=True)
    base = f"https://github.com/{repo}/releases/download/v{version}"
    name = "omarchy-xp-" + version
    archive = directory / (name + ".tar.gz")
    sums = directory / "SHA256SUMS"
    fetch(base + "/SHA256SUMS", sums)
    fetch(base + "/" + archive.name, archive)
    with archive.open("rb") as stream:
        checksum = hashlib.file_digest(stream, "sha256").hexdigest()
    if f"{checksum}  {archive.name}" not in sums.read_text().splitlines():
        raise ValueError(message("SHA-256 mismatch", "SHA-256 校验失败", "SHA-256 驗證失敗"))
    with tarfile.open(archive, "r:gz") as package:
        for item in package:
            path = Path(item.name)
            if not (item.isdir() or item.isfile()) or ".." in path.parts or not path.is_relative_to(name):
                raise ValueError(message("Invalid archive", "压缩包异常", "壓縮檔異常"))
            package.extract(item, directory, filter="data")
    root = directory / name
    if (root / "VERSION").read_text().strip() != version:
        raise ValueError(message("Version mismatch", "版本不匹配", "版本不符"))
    command = ["python3", "-B", root / "luna", "install"]
    if args.desktop_only:
        command.append("--desktop-only")
    if args.non_interactive:
        command.append("--non-interactive")
    return subprocess.call(command, stdin=subprocess.DEVNULL)


try:
    with tempfile.TemporaryDirectory(prefix="omarchy-xp-") as scratch:
        raise SystemExit(install(Path(scratch)))
except (OSError, ValueError, KeyError, tarfile.TarError, subprocess.CalledProcessError) as error:
    raise SystemExit(message("Check the release and retry", "请检查发布版本后重试", "請檢查發行版本後重試") + f" ({error})")
PY
}
install_luna_release "$@"
