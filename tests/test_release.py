"""Exercise the public bootstrap and update command without contacting GitHub."""
import hashlib
import io
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.env = dict(os.environ, TMPDIR=scratch.name, HOME=scratch.name,
                        PATH=scratch.name + os.pathsep + os.environ["PATH"])
        command = self.root / "curl"
        command.write_text("""#!/bin/bash
set -eu
while [[ $1 != -o ]]; do shift; done
url=${!#}
case ${url##*/} in
  latest) echo -n "${url%/latest}${TEST_REDIRECT:-}" ;;
  *) cp "$HOME/${url##*/}" "$2" ;;
esac
""")
        command.chmod(0o755)

    def package(self, version, extra=None):
        name = "omarchy-xp-" + version
        path = self.root / (name + ".tar.gz")
        files = {name + "/VERSION": version,
                 name + "/luna": 'import sys\nprint("received", *sys.argv[1:])'}
        if extra:
            files[extra] = "unexpected"
        with tarfile.open(path, "w:gz") as archive:
            for filename, text in files.items():
                member = tarfile.TarInfo(filename)
                member.size = len(text)
                archive.addfile(member, io.BytesIO(text.encode()))
        checksum = hashlib.sha256(path.read_bytes()).hexdigest()
        (self.root / "SHA256SUMS").write_text(f"{checksum}  {path.name}\n")
        return path

    def invoke(self, *command):
        result = subprocess.run(command, capture_output=True, text=True, env=self.env)
        self.assertFalse(any(path.is_dir() for path in self.root.glob("omarchy-xp-*")))
        return result

    def test_default_and_explicit_update(self):
        self.package("1.6.0-rc.2")
        result = self.invoke("bash", ROOT / "install.sh", "--desktop-only")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("received install --desktop-only", result.stdout)
        self.package("1.7.0")
        self.env["TEST_REDIRECT"] = "/tag/v1.7.0"
        self.assertIn("1.7.0", self.invoke(ROOT / "luna", "update").stdout)
        self.env["TEST_REDIRECT"] = "/unexpected"
        self.assertNotEqual(self.invoke(ROOT / "luna", "update").returncode, 0)
        result = self.invoke(ROOT / "luna", "update", "--version", "v1.7.0", "--non-interactive")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("received install --non-interactive", result.stdout)

    def test_failed_download_corruption_and_traversal_stop_before_install(self):
        for case in ("missing", "corrupt", "traversal"):
            with self.subTest(case=case):
                if case == "corrupt":
                    self.package("1.7.0").write_bytes(b"partial")
                if case == "traversal":
                    self.package("1.7.0", "omarchy-xp-1.7.0/../../escaped")
                result = self.invoke(ROOT / "luna", "update", "--version", "1.7.0")
                self.assertNotEqual(result.returncode, 0)
                self.assertNotIn("received", result.stdout)
                self.assertFalse((self.root / "escaped").exists())
