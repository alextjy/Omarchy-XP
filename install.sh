#!/usr/bin/env bash
# Keep the whole bootstrap in one command so a truncated pipe cannot install.
set -eu
install_luna_release() {
python3 -B - "$@" <<'PY'
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import xml.etree.ElementTree as ET

releases = "https://github.com/alextjy/Omarchy-XP/releases"
language_file = Path(os.environ.get("OMARCHY_LANGUAGE_FILE") or
                     Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config") / "omarchy/language")
try:
    language = language_file.read_text().strip()
except (OSError, UnicodeError):
    language = "en"


# The one-line installer runs before the archive's language files are available.
language = language.lower().split(".")[0].replace("_", "-").replace("-latn-", "-")
messages = {
    "No published version": {
        "zh-cn": "未找到已发布版本", "zh-tw": "找不到已發行版本",
        "hi": "कोई प्रकाशित संस्करण नहीं मिला", "es": "No hay versiones publicadas",
        "ar": "لا توجد إصدارات منشورة", "fr": "Aucune version publiée",
        "bn": "কোনো প্রকাশিত সংস্করণ পাওয়া যায়নি", "pt": "Nenhuma versão publicada",
        "id": "Belum ada versi yang dirilis", "ur": "کوئی شائع شدہ ورژن نہیں ملا",
    },
    "Invalid version": {
        "zh-cn": "版本号无效", "zh-tw": "版本號無效",
        "hi": "संस्करण संख्या अमान्य है", "es": "Número de versión no válido",
        "ar": "رقم الإصدار غير صالح", "fr": "Numéro de version non valide",
        "bn": "সংস্করণ নম্বরটি সঠিক নয়", "pt": "Número de versão inválido",
        "id": "Nomor versi tidak valid", "ur": "ورژن نمبر درست نہیں ہے",
    },
    "Downloading Omarchy XP": {
        "zh-cn": "正在下载 Omarchy XP", "zh-tw": "正在下載 Omarchy XP",
        "hi": "Omarchy XP डाउनलोड हो रहा है", "es": "Descargando Omarchy XP",
        "ar": "جارٍ تنزيل Omarchy XP", "fr": "Téléchargement d’Omarchy XP",
        "bn": "Omarchy XP ডাউনলোড হচ্ছে", "pt": "A transferir o Omarchy XP",
        "pt-br": "Baixando o Omarchy XP", "id": "Mengunduh Omarchy XP",
        "ur": "Omarchy XP ڈاؤن لوڈ ہو رہا ہے",
    },
    "SHA-256 mismatch": {
        "zh-cn": "SHA-256 校验失败", "zh-tw": "SHA-256 驗證失敗",
        "hi": "SHA-256 का मिलान नहीं हुआ", "es": "La suma SHA-256 no coincide",
        "ar": "قيمة SHA-256 غير متطابقة", "fr": "La somme SHA-256 ne correspond pas",
        "bn": "SHA-256 মেলেনি", "pt": "A soma SHA-256 não corresponde",
        "id": "Nilai SHA-256 tidak cocok", "ur": "SHA-256 کی قدر مماثل نہیں ہے",
    },
    "Invalid archive": {
        "zh-cn": "压缩包异常", "zh-tw": "壓縮檔異常",
        "hi": "संग्रह फ़ाइल अमान्य है", "es": "Archivo comprimido no válido",
        "ar": "ملف الأرشيف غير صالح", "fr": "Archive non valide",
        "bn": "আর্কাইভটি সঠিক নয়", "pt": "Ficheiro comprimido inválido",
        "pt-br": "Arquivo compactado inválido", "id": "Arsip tidak valid",
        "ur": "آرکائیو درست نہیں ہے",
    },
    "Version mismatch": {
        "zh-cn": "版本不匹配", "zh-tw": "版本不符",
        "hi": "संस्करण मेल नहीं खाते", "es": "Las versiones no coinciden",
        "ar": "الإصداران غير متطابقين", "fr": "Les versions ne correspondent pas",
        "bn": "সংস্করণ মিলছে না", "pt": "As versões não coincidem",
        "id": "Versi tidak cocok", "ur": "ورژن مختلف ہیں",
    },
    "Check the release and retry": {
        "zh-cn": "请检查发布版本后重试", "zh-tw": "請檢查發行版本後重試",
        "hi": "रिलीज़ की जाँच करके फिर कोशिश करें", "es": "Revisa la versión publicada y vuelve a intentarlo",
        "ar": "تحقق من الإصدار وحاول مرة أخرى", "fr": "Vérifiez la version publiée et réessayez",
        "bn": "প্রকাশিত সংস্করণটি যাচাই করে আবার চেষ্টা করুন", "pt": "Verifique a versão publicada e tente novamente",
        "id": "Periksa versi rilis lalu coba lagi", "ur": "شائع شدہ ورژن چیک کر کے دوبارہ کوشش کریں",
    },
}


def message(english):
    labels = messages[english]
    return labels.get(language, labels.get(language.partition("-")[0], english))


def fetch(url, target, *, headers_only=False, metadata=False):
    command = [
        "curl", "-qfsSL", "--proto", "=https", "--proto-redir", "=https", "--retry", "3",
        "--connect-timeout", "15", "--max-time", "300", "-o", target,
    ]
    if headers_only:
        command.extend(["--head", "-w", "%{url_effective}"])
    if metadata:
        command.extend(["--max-time", "15", "--retry", "1", "--max-filesize", "2097152"])
    return subprocess.check_output([*command, url], text=True)


def version_key(version):
    core, _, candidate = version.partition("-rc.")
    return (*map(int, core.split(".")), not candidate, int(candidate or 0))


def discover(directory):
    latest = fetch(releases + "/latest", os.devnull, headers_only=True, metadata=True).rstrip("/")
    if latest != releases:
        return latest.removeprefix(releases + "/tag/v")
    # GitHub sends /latest to the release list before the first stable tag.
    # Only accept links to this project's published release candidates.
    feed = directory / "releases.atom"
    fetch(releases + ".atom", feed, metadata=True)
    candidates = []
    for link in ET.parse(feed).iterfind("{*}entry/{*}link"):
        match = re.fullmatch(re.escape(releases) + r"/tag/v([0-9]+\.[0-9]+\.[0-9]+-rc\.[0-9]+)",
                             link.get("href", ""))
        if match:
            candidates.append(match[1])
    if not candidates:
        raise ValueError(message("No published version"))
    return max(candidates, key=version_key)


def install(directory):
    parser = argparse.ArgumentParser(prog="install.sh", allow_abbrev=False)
    parser.add_argument("--version")
    parser.add_argument("--desktop-only", action="store_true")
    parser.add_argument("--non-interactive", action="store_true")
    parser.add_argument("--check", metavar="INSTALLED")
    args = parser.parse_args()
    version = args.version
    if version is None:
        version = discover(directory)
    version = version.removeprefix("v")
    pattern = r"[0-9]+\.[0-9]+\.[0-9]+(?:-rc\.[0-9]+)?"
    if not re.fullmatch(pattern, version) or (args.check is not None and not re.fullmatch(pattern, args.check)):
        raise ValueError(message("Invalid version"))
    if args.check is not None:
        # A stable installation never opts into the candidate channel.
        newer = version_key(version) > version_key(args.check) and ("-rc." in args.check or "-rc." not in version)
        print(version if newer else args.check)
        return 0
    print(message("Downloading Omarchy XP"), version, flush=True)
    base = f"{releases}/download/v{version}"
    name = "omarchy-xp-" + version
    archive = directory / (name + ".tar.gz")
    sums = directory / "SHA256SUMS"
    fetch(base + "/SHA256SUMS", sums)
    fetch(base + "/" + archive.name, archive)
    with archive.open("rb") as stream:
        checksum = hashlib.file_digest(stream, "sha256").hexdigest()
    if f"{checksum}  {archive.name}" not in sums.read_text().splitlines():
        raise ValueError(message("SHA-256 mismatch"))
    with tarfile.open(archive, "r:gz") as package:
        for item in package:
            path = Path(item.name)
            if not (item.isdir() or item.isfile()) or ".." in path.parts or not path.is_relative_to(name):
                raise ValueError(message("Invalid archive"))
            package.extract(item, directory, filter="data")
    root = directory / name
    if (root / "VERSION").read_text().strip() != version:
        raise ValueError(message("Version mismatch"))
    command = ["python3", "-B", root / "luna", "install"]
    if args.desktop_only:
        command.append("--desktop-only")
    if args.non_interactive:
        command.append("--non-interactive")
    return subprocess.call(command, stdin=subprocess.DEVNULL)


try:
    with tempfile.TemporaryDirectory(prefix="omarchy-xp-") as scratch:
        raise SystemExit(install(Path(scratch)))
except (OSError, ValueError, KeyError, ET.ParseError, tarfile.TarError, subprocess.CalledProcessError) as error:
    raise SystemExit(message("Check the release and retry") + f" ({error})")
PY
}
install_luna_release "$@"
