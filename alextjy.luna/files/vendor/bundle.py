"""Rebuild sources.tar.xz from verified upstream releases in the current directory.

Only for updating vendored libraries. CMake consumes the checked-in source
bundle directly, without running this script or downloading anything.
"""

from hashlib import sha256
from pathlib import Path, PurePosixPath
import tarfile


# The 7-Zip distribution includes the LGPL, BSD and unRAR terms in DOC/.
# Its RAR decoder may not be used to develop a RAR-compatible archiver.
releases = {
    "7zip": (
        "https://github.com/ip7z/7zip/releases/download/26.06/7z2606-src.tar.xz",
        "a4e374c8f864f51df48c2cfd0e1413ec3b2ea030deae852d6a655402ebb61ac4"),
    "libarchive": (
        "https://github.com/libarchive/libarchive/releases/download/v3.8.11/libarchive-3.8.11.tar.xz",
        "a3dc0872b1b39da34dc18ef1b944f0f11ffd37425d70ae04be679279f1cf43d2"),
    "zlib": (
        "https://zlib.net/zlib-1.4.tar.gz",
        "02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584"),
    "bzip2": (
        "https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz",
        "ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269"),
    "xz": (
        "https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.xz",
        "753b33d20371fc0765e202763ef7771000b255fcb0b73951cf8c2baa86be47d2"),
    "lz4": (
        "https://github.com/lz4/lz4/archive/refs/tags/v1.11.1.tar.gz",
        "683fed08a844ad012196381e40badf80c0bbe4962959761416d41c9e67d77ec7"),
    "zstd": (
        "https://github.com/facebook/zstd/releases/download/v1.6.0/zstd-1.6.0.tar.gz",
        "2ba599ae2a257976278e7e71e998433a387bfd18aa7b78678229fd5d84f5e9b8"),
}


def keep(package, path):
    if path.name.startswith(("COPYING", "LICENSE", "AUTHORS", "README")):
        return True
    if package == "7zip":
        return path.parts[0] in {"C", "CPP", "DOC", "Asm"}
    if package == "libarchive":
        return (path.name == "CMakeLists.txt" or path.parts[0] == "build"
                or (path.parts[0] == "libarchive" and "test" not in path.parts))
    if package == "xz":
        return path.name == "CMakeLists.txt" or path.parts[0] in {"cmake", "lib", "src"}
    if package in {"zstd", "lz4"}:
        return path.parts[0] == "lib"
    return len(path.parts) == 1 and path.suffix in {".c", ".h"}


def bundle():
    output = Path(__file__).with_name("sources.tar.xz")
    with tarfile.open(output.with_suffix(".tmp"), "w:xz") as dest:
        for package, (url, digest) in releases.items():
            release = Path(url.split("/")[-1])
            if sha256(release.read_bytes()).hexdigest() != digest:
                raise ValueError(f"Unexpected checksum for {release}")
            with tarfile.open(release) as source:
                for member in source:
                    if not member.isfile():
                        continue
                    path = PurePosixPath(member.name)
                    if package != "7zip":
                        path = PurePosixPath(*path.parts[1:])
                    if not keep(package, path):
                        continue
                    info = tarfile.TarInfo(f"{package}/{path}")
                    info.size = member.size
                    dest.addfile(info, source.extractfile(member))
    output.with_suffix(".tmp").replace(output)


if __name__ == "__main__":
    bundle()
