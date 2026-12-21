"""Resolve AppImage update information without executing the image."""
from dataclasses import dataclass
from fnmatch import fnmatchcase
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
from urllib.parse import quote, urljoin, urlsplit

from luna_i18n import tr


@dataclass(frozen=True)
class Release:
    url: str
    filename: str
    size: int
    sha1: str
    sha256: str = ""


def inspect_image(path):
    """Read the runtime's ELF section table, never the executable's command line."""
    with path.open("rb") as stream:
        size = path.stat().st_size

        def read(offset, length):
            if offset + length > size or length > 4_194_304:
                raise ValueError(tr("Invalid AppImage file."))
            stream.seek(offset)
            data = stream.read(length)
            if len(data) != length:
                raise ValueError(tr("Invalid AppImage file."))
            return data

        header = read(0, 64)
        if (header[:4] != b"\x7fELF" or header[4] not in (1, 2) or header[5] not in (1, 2)
                or header[8:11] not in (b"AI\x01", b"AI\x02")):
            raise ValueError(tr("Invalid AppImage file."))
        endian = "<" if header[5] == 1 else ">"
        kind, machine = struct.unpack_from(endian + "HH", header, 16)
        if kind not in (2, 3) or not machine:
            raise ValueError(tr("Invalid AppImage file."))
        arch = header[4:6] + header[18:20]
        if header[10] == 1:
            if read(32769, 5) != b"CD001":
                raise ValueError(tr("Invalid AppImage file."))
            return arch.hex(), 0, read(33651, 512).split(b"\0")[0].decode("ascii", "replace").strip()

        # Section names are offsets into the string table named by e_shstrndx.
        wide = header[4] == 2
        table, = struct.unpack_from(endian + ("Q" if wide else "I"), header, 40 if wide else 32)
        stride, count, names = struct.unpack_from(endian + "HHH", header, 58 if wide else 46)
        if stride != (64 if wide else 40) or not 0 < names < count or table < 52:
            raise ValueError(tr("Invalid AppImage file."))
        sections = read(table, count * stride)
        fields = struct.Struct(endian + ("I20xQQ" if wide else "I12xII"))
        _, start, length = fields.unpack_from(sections, names * stride)
        strings = read(start, length)
        _, start, length = fields.unpack_from(sections, (count - 1) * stride)
        payload = max(table + len(sections), start + length)
        filesystem = read(payload, 96)
        if filesystem.startswith(b"hsqs"):
            used, = struct.unpack_from("<Q", filesystem, 40)
            if used < 96 or payload + used > size:
                raise ValueError(tr("Invalid AppImage file."))
        elif not filesystem.startswith(b"DWARFS"):
            raise ValueError(tr("Invalid AppImage file."))
        for index in range(count):
            name, start, length = fields.unpack_from(sections, index * stride)
            if strings.startswith((b".upd_info\0", b".upd-info\0"), name) and length <= 65536:
                info = read(start, length).split(b"\0")[0].decode("ascii", "replace").strip()
                return arch.hex(), payload, info
        return arch.hex(), payload, ""


def https(url):
    parsed = urlsplit(url)
    if (parsed.scheme != "https" or not parsed.hostname or parsed.username is not None
            or "\\" in url or not url.isprintable() or " " in url or len(url) > 8192):
        raise ValueError(tr("Invalid AppImage update URL."))
    return url


def update_source(info):
    if not info.isascii() or not info.isprintable() or len(info) > 2048:
        return ""
    match info.split("|"):
        case ["zsync", url]:
            try:
                https(url)
            except ValueError:
                return ""
            return info
        case ["gh-releases-zsync", owner, repo, tag, pattern]:
            if (all(re.fullmatch(r"[\w-][\w.-]*", part) for part in (owner, repo))
                    and tag and "/" not in pattern and pattern.endswith(".zsync")):
                return info
    return ""


def fetch(url, *, output=None, limit=4_000_000, header=False):
    progress = bool(output and sys.stderr.isatty())
    args = ["curl", "-qgL", "--progress-bar" if progress else "-sS",
            "--fail-with-body", "--proto", "=https", "--proto-redir", "=https",
            "--connect-timeout", "8", "--max-time", "300" if output else "15",
            "--max-filesize", str(limit)]
    if header:
        args += ["--range", "0-16383"]
    if output:
        args += ["--output", str(output)]
    result = subprocess.run([*args, "--", https(url)], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                            stderr=None if progress else subprocess.PIPE)
    if result.returncode:
        if urlsplit(url).hostname == "api.github.com" and b"rate limit" in result.stdout.lower():
            raise ValueError(tr("GitHub request limit reached. Try again later."))
        detail = (result.stderr or b"").decode(errors="replace").strip()[:200]
        raise ValueError(tr("AppImage download failed ({0})", detail or result.returncode))
    return result.stdout


def github_assets(owner, repo, tag, pattern):
    base = f"https://api.github.com/repos/{owner}/{repo}/releases"
    if tag in ("latest-all", "latest-pre"):
        releases = json.loads(fetch(base))
        release = next((r for r in releases if not r["draft"] and (tag == "latest-all" or r["prerelease"])), {})
    else:
        target = "latest" if tag == "latest" else "tags/" + quote(tag, safe="")
        release = json.loads(fetch(f"{base}/{target}"))
    assets = release.get("assets", [])
    matches = [item for item in assets if fnmatchcase(item["name"], pattern)]
    if len(matches) != 1:
        raise ValueError(tr("Expected one matching AppImage update on GitHub."))
    control = matches[0]
    image = next((item for item in assets if item["name"] == control["name"].removesuffix(".zsync")), None)
    if not image:
        raise ValueError(tr("Expected one matching AppImage update on GitHub."))
    return https(control["browser_download_url"]), image


def latest(info):
    """Read the zsync header only. Resolve relative URLs before CDN redirects."""
    source = update_source(info)
    if not source:
        raise ValueError(tr("Use Update from file for this AppImage."))
    kind, *parts = source.split("|")
    image = None
    if kind == "gh-releases-zsync":
        url, image = github_assets(*parts)
    else:
        url, = parts
    header = fetch(url, header=True)[:16384].replace(b"\r\n", b"\n").partition(b"\n\n")[0]
    fields = {}
    for line in header.decode("utf-8").splitlines():
        key, _, value = line.partition(":")
        fields.setdefault(key.lower(), value.strip())
    sha1 = fields.get("sha-1", "").lower()
    size = fields.get("length", "")
    if (not fields.get("zsync") or not re.fullmatch(r"[0-9a-f]{40}", sha1)
            or not re.fullmatch(r"[1-9][0-9]{0,10}", size)):
        raise ValueError(tr("Invalid AppImage update information."))
    filename = fields.get("filename", "")
    if not filename or Path(filename).name != filename or not filename.isprintable():
        raise ValueError(tr("Invalid AppImage update information."))
    digest = ""
    if image:
        target = image["browser_download_url"]
        digest = (image.get("digest") or "").removeprefix("sha256:")
        if image["size"] != int(size) or (digest and not re.fullmatch(r"[0-9a-f]{64}", digest)):
            raise ValueError(tr("Invalid AppImage update information."))
    else:
        target = urljoin(url, fields.get("url") or quote(filename))
    return Release(https(target), filename, int(size), sha1, digest)
