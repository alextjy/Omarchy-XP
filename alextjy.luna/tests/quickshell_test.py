"""Exercise Quickshell components with a private home, runtime directory and offscreen display."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


@unittest.skipUnless(shutil.which("quickshell"), "requires Quickshell")
class QuickshellTest(unittest.TestCase):
    def setUp(self):
        self.home = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.shell = self.home / "shell"
        (self.shell / "Commons").mkdir(parents=True)
        self.stage("LunaField.qml", "LunaRail.qml", "LunaSelection.qml", "CommandProcess.qml", "LunaScrollInput.qml", "lock/Nearby.js", "Settings.js")
        (self.shell / "Commons/Util.qml").write_text("""pragma Singleton
import QtQml
QtObject {
    function execArgv(args) { console.log("exec", args.join(" ")) }
    function fileUrl(path) { return "file://" + path }
}
""")
        (self.shell / "Commons/Style.qml").write_text("""pragma Singleton
import QtQml
QtObject {
    property var font: ({family: "sans-serif", body: 15, title: 16, caption: 13, bodySmall: 14, heading: 18})
    property bool reduceMotion: false
    function space(n) { return n }
    function duration(n) { return n }
}
""")
        (self.shell / "Commons/I18n.qml").write_text("""pragma Singleton
import QtQml
import Quickshell
QtObject { readonly property string configHome: Quickshell.env("HOME") + "/.config" }
""")

    def stage(self, *patterns):
        plugin = Path(__file__).resolve().parents[1]
        for pattern in patterns:
            files = list(plugin.glob(pattern))
            self.assertTrue(files, pattern)
            for path in files:
                target = self.shell / path.relative_to(plugin)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, target)

    def launch(self, source, **environment):
        stage = Path(__file__).resolve().parents[2] / "luna_installer/stage_k1.py"
        subprocess.run(["python3", "-B", stage, self.shell], check=True)
        config = self.shell / "shell.qml"
        config.write_text(source)
        result = subprocess.run(["quickshell", "-p", config], cwd=self.home, timeout=12, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                env={"PATH": str(self.home) + os.pathsep + os.environ["PATH"],
                                     "HOME": str(self.home), "TMPDIR": str(self.home),
                                     "XDG_RUNTIME_DIR": str(self.home), "LANG": "C.UTF-8",
                                     "QT_QPA_PLATFORM": "offscreen", **environment})
        self.assertEqual(result.returncode, 0, result.stdout)
        return result.stdout
