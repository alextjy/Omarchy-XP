"""Use the shipped launcher and the built binary in a disposable display-free account."""
import base64
import fcntl
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[3]
BINARY = Path(sys.argv.pop(1))
SOURCE = ROOT / "alextjy.luna/files/src"


def single_page_pdf():
    stream = b"BT /F1 12 Tf 10 50 Td (Luna) Tj ET"
    objects = [b"<< /Type /Catalog /Pages 2 0 R >>",
               b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
               b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Contents 4 0 R "
               b"/Resources << /Font << /F1 5 0 R >> >> >>",
               b"<< /Length %d >>\nstream\n%s\nendstream" % (len(stream), stream),
               b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"]
    output = b"%PDF-1.4\n"
    offsets = b"0000000000 65535 f \n"
    for index, obj in enumerate(objects, 1):
        offsets += b"%010d 00000 n \n" % len(output)
        output += b"%d 0 obj\n%s\nendobj\n" % (index, obj)
    return (output + b"xref\n0 6\n" + offsets +
            b"trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % len(output))


class NativeControlTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.home = Path(scratch.name)
        self.env = {"HOME": str(self.home), "TMPDIR": str(self.home), "PATH": "/usr/bin", "LANG": "C.UTF-8",
                    "XDG_RUNTIME_DIR": str(self.home), "QT_QPA_PLATFORM": "no-display"}
        target = self.home / ".local/state/omarchy/luna-files/luna-files"
        target.parent.mkdir(parents=True)
        shutil.copy(BINARY, target)
        self.folder = self.home / "中文"
        self.folder.mkdir()
        self.file = self.folder / "sample.txt"
        self.file.write_text("Luna")

    def invoke(self, name, *, code=0, **params):
        process = subprocess.run([ROOT / "luna", "run", name, "-"], env=self.env,
                                 input=json.dumps(params, default=str), capture_output=True,
                                 text=True, timeout=20)
        self.assertEqual(process.returncode, code, (name, process.stdout[:300], process.stderr[:200]))
        return json.loads(process.stdout)

    def mcp(self, name, **params):
        requests = [
            {"id": 1, "method": "initialize", "params": {"protocolVersion": "2025-11-25"}},
            {"id": 2, "method": "tools/call", "params": {"name": "run_action",
                                                      "arguments": {"action": name, "arguments": params}}},
        ]
        data = "".join(json.dumps({"jsonrpc": "2.0", **row}, default=str) + "\n" for row in requests)
        process = subprocess.run([ROOT / "luna", "mcp", "--allow", "files", "--allow", "security"],
                                 env=self.env, input=data, text=True, capture_output=True, check=True, timeout=20)
        result = json.loads(process.stdout.splitlines()[-1])["result"]
        self.assertFalse(result["isError"], result["structuredContent"])
        return result["structuredContent"]

    def test_every_explorer_option_and_remember_views_switch(self):
        shortcuts = self.mcp("files.help")["shortcuts"]
        self.assertTrue(any(row["action"] == "Quick View" and row["keys"] == "Space" for row in shortcuts))
        before = self.invoke("files.settings")
        self.assertEqual(before["sidebarWidth"], 176)
        self.assertFalse(before["toolbar"])
        self.assertEqual(before, self.mcp("files.settings"))
        toolbar = (SOURCE / "toolbar.cpp").read_text().split("QAction *>> actions{")[1].split("};")[0]
        self.assertEqual(before["toolOrder"], re.findall(r'\{"(\w+)"', toolbar))
        self.invoke("files.configure", path=self.folder, changes={"view": 1})
        changes = {"view": 3, "rememberViews": False, "sidebarWidth": 240, "favorites": [str(self.folder)],
                   "toolOrder": before["toolOrder"][::-1], "tasks": False, "toolbar": False,
                   "addressBar": False, "status": False, "hidden": True}
        self.assertEqual(changes, self.mcp("files.configure", changes=changes, path=self.folder))
        self.assertEqual(changes, self.invoke("files.settings", path=self.folder))
        self.assertEqual(changes, self.invoke("files.settings", location="search"))
        self.assertEqual(changes, self.invoke("files.settings"))
        self.invoke("files.configure", changes={"rememberViews": True})
        self.assertEqual(self.mcp("files.settings", path=self.folder)["view"], 1)
        self.invoke("files.configure", changes={"view": 4}, location="search")
        self.assertEqual(self.mcp("files.settings", location="search")["view"], 4)
        self.invoke("files.configure", changes={"favorites": []}, expected=[], code=1)
        self.assertEqual(self.invoke("files.settings")["favorites"], [str(self.folder)])

    def test_sort_filter_recursive_size_and_disk_tree(self):
        duplicate = self.folder / "link.txt"
        duplicate.hardlink_to(self.file)
        single = self.invoke("files.properties", path=self.file)
        pair = self.mcp("files.properties", path=self.file, additional=[duplicate])
        self.assertEqual((pair["size"], pair["files"], pair["allocated"]), (8, 2, single["allocated"]))
        (self.folder / ".hidden").write_text("x")
        (self.folder / "larger.txt").write_text("longer")
        self.assertEqual(len(self.invoke("files.list", path=self.folder)["items"]), 3)
        self.invoke("files.configure", changes={"hidden": True})
        items = self.mcp("files.list", path=self.folder, sort="size", descending=True)["items"]
        self.assertEqual([item["size"] for item in items], [6, 4, 4, 1])
        items = self.invoke("files.search", path=self.folder, pattern="*.txt", filter="SAMPLE")["items"]
        self.assertEqual([item["name"] for item in items], [self.file.name])
        child = self.folder / "contained"
        child.mkdir()
        (child / "child").write_text("example")
        self.assertEqual(self.invoke("files.properties", path=self.folder)["size"], 22)
        usage = self.mcp("files.usage", path=self.folder, depth=2, filter="contained", metric="files", apparent=True)
        self.assertEqual([row["depth"] for row in usage["items"]], [0, 1, 2])
        self.assertEqual(usage["items"][-1]["name"], "child")
        self.invoke("files.usage", path=self.folder, candidates=True, metric="age")
        self.invoke("files.usage", path=self.folder, depth=13, code=1)
        self.assertIn("items", self.invoke("files.drives", sort="name"))

    def test_trash_only_erases_the_confirmed_unchanged_entries(self):
        first = self.invoke("files.trash", path=self.file)["trashPath"]
        second = self.folder / "second"
        second.write_text("saved")
        self.invoke("files.trash", path=second)
        snapshot = self.mcp("trash.list")["expected"]
        self.assertEqual(len(snapshot), 2)
        self.assertEqual(sum(row["count"] for row in self.invoke("trash.properties")["volumes"]), 2)
        self.assertNotIn("expected", self.invoke("trash.list", filter="sample"))
        self.invoke("trash.empty", expected=snapshot, confirm=False, code=1)
        Path(first).write_text("replaced since confirmation")
        self.assertEqual(self.invoke("trash.empty", expected=snapshot, confirm=True, code=1)["error"]["code"], "conflict")
        snapshot = self.invoke("trash.list")["expected"]
        self.assertEqual(len(snapshot), 2)
        later = self.invoke("files.trash", path=self.folder)["trashPath"]
        self.assertEqual(self.mcp("trash.empty", expected=snapshot, confirm=True)["completed"], 2)
        self.assertEqual([row["path"] for row in self.invoke("trash.list")["items"]], [later])

    def test_previews_without_a_display(self):
        self.assertEqual(self.mcp("files.preview", path=self.file)["text"], "Luna")
        image = next((ROOT / "alextjy.luna/avatars").glob("*.png"))
        preview = self.invoke("files.preview", path=image, maxEdge=32, rotation=90)
        self.assertTrue(base64.b64decode(preview["pngBase64"]).startswith(b"\x89PNG"))
        self.assertEqual(max(preview["width"], preview["height"]), 32)
        self.invoke("files.preview", path=image, rotation=1, code=1)
        first = self.folder / "one.png"
        second = self.folder / "two.png"
        for picture in (first, second):
            shutil.copy(image, picture)
        self.assertEqual(self.mcp("files.preview", path=first, step=-1)["path"], str(second))
        self.assertEqual(self.invoke("files.preview", path=second, step=1)["path"], str(first))
        result = self.mcp("files.compressImages", paths=[first, second], format="jpg", maxEdge=48)
        self.assertEqual(len(result["created"]), 2)
        self.assertTrue(all(Path(path).is_file() for path in result["created"]))
        result = self.invoke("files.compressImages", paths=[first, self.folder / "missing.png"], format="png", code=1)
        self.assertEqual(len(result["error"]["created"]), 1)
        pdf = self.folder / "fixture.pdf"
        pdf.write_bytes(single_page_pdf())
        page = self.invoke("files.preview", path=pdf, page=1, maxEdge=200, rotation=90)
        self.assertEqual((page["width"], page["height"], page["pages"]), (100, 200, 1))
        self.assertIn("Luna", page["text"])
        self.invoke("files.preview", path=pdf, page=2, code=1)
        audio = self.folder / "fixture.wav"
        audio.write_bytes(b"\0" * (256 * 1024) + b"tail")
        chunk = self.invoke("files.preview", path=audio)
        self.assertFalse(chunk["eof"])
        tail = self.mcp("files.preview", path=audio, offset=chunk["nextOffset"])
        self.assertTrue(tail["eof"])
        self.assertEqual(base64.b64decode(tail["base64"]), b"tail")
        archive = self.home / "preview.zip"
        self.invoke("archive.create", destination=archive, members=[self.file, pdf])
        items = self.invoke("archive.list", path=archive, filter="TXT")["items"]
        self.assertEqual([entry["size"] for entry in items], [4])
        self.assertEqual(self.mcp("archive.preview", path=archive, member=self.file.name)["text"], "Luna")
        self.invoke("archive.preview", path=archive, member="../sample.txt", code=1)

    def test_archive_worker_waits_for_resume_before_publishing(self):
        # Hold the supervisor lock and pause before starting the real native worker.
        # This also exercises very small archives without relying on compression speed.
        job_id = "3" * 32
        job = self.home / ".local/state/omarchy/luna-control/jobs" / job_id
        job.parent.mkdir(parents=True)
        job.with_suffix(".json").write_text(json.dumps({"id": job_id, "state": "running", "action": "archive.create"}))
        output = self.home / "archive.zip"
        packet = {"version": 1, "job": job_id, "action": "archive.create",
                  "arguments": {"members": [str(self.file)], "destination": str(output)}}
        with job.with_suffix(".lock").open("w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            self.assertEqual(self.mcp("jobs.pause", id=job_id)["state"], "pausing")
            with subprocess.Popen([BINARY, "--control"], env=self.env, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, text=True) as worker:
                try:
                    worker.stdin.write(json.dumps(packet))
                    worker.stdin.close()
                    deadline = time.monotonic() + 10
                    while time.monotonic() < deadline:
                        status = self.invoke("jobs.get", id=job_id)
                        if status["state"] == "paused" or worker.poll() is not None:
                            break
                        time.sleep(0.05)
                    self.assertEqual(status["state"], "paused")
                    self.assertFalse(output.exists())
                    self.assertEqual(self.invoke("jobs.resume", id=job_id)["state"], "running")
                    self.assertEqual(worker.wait(timeout=10), 0)
                    self.assertEqual(json.load(worker.stdout)["result"]["completed"], 1)
                finally:
                    if worker.poll() is None:
                        worker.kill()
        self.assertTrue(output.is_file())

    def test_files_preferences_replacement_and_archive(self):
        options = self.invoke("files.settings")
        self.invoke("files.configure", changes={"view": 8, "hidden": True}, code=1)
        self.assertEqual(options, self.invoke("files.settings"))
        result = self.invoke("files.configure", changes={"favorites": [self.folder], "view": 1}, path=self.folder)
        self.assertEqual(result["favorites"], [str(self.folder)])
        self.assertEqual(result["view"], 1)
        self.assertEqual(self.invoke("files.settings")["view"], options["view"])
        self.assertEqual(self.invoke("files.settings", location="trash")["view"], 5)
        self.invoke("files.configure", changes={"view": 3}, location="trash")
        self.assertEqual(self.invoke("files.settings", location="trash")["view"], 3)
        self.invoke("files.configure", changes={}, resetViews=True)
        self.assertEqual(self.invoke("files.settings", location="trash")["view"], 5)
        self.assertEqual(self.invoke("files.search", path=self.folder, pattern="*.txt")["items"][0]["size"], 4)
        output = self.folder / "copy"
        first = self.invoke("files.copy", path=self.file, destination=output)
        self.invoke("files.undo", steps=first["undo"])
        self.assertFalse(output.exists())
        second = self.invoke("files.copy", path=self.file, destination=output)
        stamp = self.invoke("files.properties", path=output)["identity"]
        output.write_text("later change")
        self.invoke("files.undo", steps=second["undo"], code=1)
        self.invoke("files.copy", path=self.file, destination=output, replace=stamp, code=1)
        self.invoke("files.erase", path=output, expected=stamp, confirm=True, code=1)
        self.assertEqual(output.read_text(), "later change")
        item = self.invoke("files.trash", path=output)
        self.invoke("trash.restore", path=item["trashPath"])
        self.assertEqual(output.read_text(), "later change")
        archive = self.home / "files.zip"
        self.invoke("archive.create", destination=archive, members=[self.file])
        self.assertEqual(self.invoke("archive.list", path=archive)["items"][0]["path"], self.file.name)
        self.invoke("archive.test", path=archive)
        extracted = self.home / "restored"
        self.invoke("archive.extract", path=archive, destination=extracted)
        self.assertEqual((extracted / self.file.name).read_text(), "Luna")

    def test_image_formats_and_worker_isolation(self):
        source = next((ROOT / "alextjy.luna/avatars").glob("*.png"))
        image = self.home / "saved.jpeg"
        self.env["LUNA_CONTROL_JOB"] = str(self.home / "untrusted")
        self.invoke("files.compressImage", path=source, destination=image, maxEdge=16)
        info = self.invoke("files.properties", path=image)
        self.assertEqual(max(info["width"], info["height"]), 16)
        self.assertEqual(self.invoke("files.compressImage", path=source, destination=image,
                                     code=1)["error"]["code"], "conflict")
        self.invoke("files.compressImage", path=source, destination=self.home / "bad.png", quality=0, code=1)
        self.invoke("files.copy", path=image, destination=self.folder / "copy")
        self.assertFalse((self.home / "untrusted.progress").exists())
        self.invoke("localsend.receive", destination=self.folder, localOnly=True, code=1)

    def test_scan_settings_report_and_private_analysis(self):
        options = self.invoke("clamav.settings")
        source = (SOURCE / "clamav_scan.cpp").read_text()
        flags = set()
        for group in ("checks", "formats", "limits"):
            section = source.split("const Option " + group + "[] = {")[1].split("};")[0]
            flags.update(re.findall(r'\{"([\w-]+)"', section))
        self.assertEqual(options.keys(), flags)
        edits = {key: not value if isinstance(value, bool) else value + 1 for key, value in options.items()}
        self.assertEqual(self.mcp("clamav.configure", changes=edits), edits)
        self.assertEqual(self.invoke("clamav.settings"), edits)
        self.assertEqual(self.mcp("clamav.reset"), options)
        self.assertEqual(self.invoke("clamav.settings"), options)
        scanner = self.home / "clamscan"
        scanner.write_text('#!/bin/sh\necho "$HOME/secret-path: Mock.Signature FOUND"\nexit 1\n')
        scanner.chmod(0o700)
        self.env["PATH"] = str(self.home) + ":/usr/bin"
        report = self.home / "output.txt"
        result = self.invoke("clamav.scan", path=self.file, report=report)
        self.assertEqual(report.read_text(), result["report"])
        self.assertEqual(result["signatures"], ["Mock.Signature"])
        self.invoke("clamav.scan", path=self.file, report=report, code=1)
        prompt = self.mcp("clamav.analysis", evidence=result)["prompt"]
        self.assertIn("Mock.Signature", prompt)
        self.assertNotIn("secret-path", prompt)
        for name in ("systemctl", "journalctl"):
            tool = self.home / name
            tool.write_text("#!/bin/sh\nexit 1\n")
            tool.chmod(0o700)

        def matching(result):
            return [row for row in result["items"] if row["path"] == str(self.home / "secret-path")]

        pending, = matching(self.mcp("clamav.history", view="pending"))
        self.assertEqual(pending["threat"], "Mock.Signature")
        self.invoke("clamav.handle", id=pending["id"], operation="dismiss", confirm=True)
        self.assertEqual(matching(self.invoke("clamav.history", view="pending")), [])
        self.assertEqual(matching(self.mcp("clamav.history", view="quarantine")), [])
        handled, = matching(self.mcp("clamav.history", view="handled"))
        self.assertEqual(handled["id"], pending["id"])
        self.mcp("clamav.handle", id=handled["id"], operation="reopen", confirm=True)
        self.assertEqual(matching(self.invoke("clamav.history", view="pending")), [pending])

    def test_scanner_and_upload_require_the_confirmed_digest(self):
        options = self.invoke("clamav.settings")
        self.invoke("clamav.configure", changes={"recursive": False, "unknown": True}, code=1)
        self.assertEqual(options, self.invoke("clamav.settings"))
        changed = self.invoke("clamav.configure", changes={"recursive": not options["recursive"]})
        self.assertNotEqual(changed["recursive"], options["recursive"])
        digest = self.invoke("virustotal.hash", path=self.file)["sha256"]
        self.assertEqual(digest, hashlib.sha256(self.file.read_bytes()).hexdigest())
        self.file.write_text("changed")
        result = self.invoke("virustotal.upload", path=self.file, confirm=True, sha256=digest, code=1)
        self.assertEqual(result["error"]["code"], "conflict")

    def wait(self, job, key=None):
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            status = self.invoke("jobs.get", id=job)
            if status["state"] not in ("running", "cancelling"):
                self.assertIsNone(key, status)
                return status
            if key in status.get("progress", {}):
                return status["progress"]
            time.sleep(0.1)
        self.fail("Job timed out")

    def offer(self):
        incoming = self.home / "incoming"
        incoming.mkdir()
        receive = self.invoke("jobs.start", action="localsend.receive",
                              arguments={"destination": incoming, "seconds": 25, "localOnly": True})["id"]
        info = self.wait(receive, "port")
        peer = {"address": "127.0.0.1", "port": info["port"]}
        fingerprint = self.invoke("localsend.info", **peer)["fingerprint"]
        self.assertEqual(fingerprint, info["fingerprint"])
        send = self.invoke("jobs.start", action="localsend.send", arguments={
            **peer, "fingerprint": fingerprint, "paths": [self.file], "confirm": True})["id"]
        offer = self.wait(receive, "offer")
        self.assertEqual(offer["files"], [{"name": "sample.txt", "size": 4}])
        self.invoke("localsend.accept", id=receive, offer="stale", confirm=True, code=1)
        self.assertFalse(list(incoming.iterdir()))
        return send, receive, offer["offer"], incoming

    def test_loopback_offer_requires_approval_and_matches_certificate(self):
        send, receive, offer, incoming = self.offer()
        chosen = self.home / "selected"
        chosen.mkdir()
        self.invoke("localsend.accept", id=receive, offer=offer, confirm=True, destination=chosen)
        for job in (send, receive):
            self.assertEqual(self.wait(job)["state"], "completed")
            self.invoke("jobs.delete", id=job)
        self.assertFalse(list(incoming.iterdir()))
        self.assertEqual((chosen / self.file.name).read_text(), "Luna")

    def test_reject_offer(self):
        send, receive, offer, incoming = self.offer()
        self.invoke("localsend.reject", id=receive, offer="stale", code=1)
        self.invoke("localsend.reject", id=receive, offer=offer)
        self.assertEqual(self.wait(receive)["result"]["error"]["code"], "cancelled")
        self.assertEqual(self.wait(send)["state"], "failed")
        self.assertFalse(list(incoming.iterdir()))

    def test_cancel_worker(self):
        job = self.invoke("jobs.start", action="localsend.receive",
                          arguments={"destination": self.folder, "localOnly": True})["id"]
        self.wait(job, "port")
        self.invoke("jobs.cancel", id=job)
        self.assertEqual(self.wait(job)["state"], "cancelled")
        self.invoke("jobs.delete", id=job)


if __name__ == "__main__":
    unittest.main()
