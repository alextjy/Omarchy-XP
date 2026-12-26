"""Run the source checks against small, independent application pages."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


class DesignRules(unittest.TestCase):
    def check(self, files):
        with tempfile.TemporaryDirectory() as directory:
            for name, source in files.items():
                (Path(directory) / name).write_text(source)
            lint = Path(__file__).resolve().parents[1] / "lint.py"
            return subprocess.run(
                [sys.executable, "-B", lint, "--adapter", "App", "--adapter", "panel.h", directory],
                capture_output=True, text=True, timeout=15,
            )

    def test_accepted(self):
        result = self.check({
            "Settings.qml": "Kit.Page { AppCheck { anchors.margins: metrics.space(K1.gap) } }",
            "options.js": "const defaults = { gap: 0, threshold: 36 }",
            "Row.qml": "RowLayout { AppButton { } }",
            "panel.cpp": '#include "panel.h"\nauto *title = new QLabel;',
            "mobile.xml": '<Button style="@style/K1Action" android:padding="@dimen/k1_gap"/>',
        })
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_distribution_rejects_reverse_dependencies(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "application").mkdir()
            kit = shutil.copytree(Path(__file__).resolve().parents[1], root / "kit",
                                  ignore=shutil.ignore_patterns("build", ".git", ".gradle"))
            command = [sys.executable, "-B", kit / "build.py", "--check", "--host-prefixes", root.name]
            for name, source, message in [
                ("View.qml", "import Client.Controls", "External module"),
                ("View.qml", "import '../application'", "Unavailable import"),
                ("view.cpp", '#include "../application/view.h"', "Unavailable import"),
                ("generate.py", f"import {root.name.upper()}.assets", "depends on the host"),
            ]:
                with self.subTest(source=source):
                    probe = kit / name
                    probe.write_text(source)
                    result = subprocess.run(command, capture_output=True, text=True, timeout=15)
                    probe.unlink()
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(message, result.stderr)

    def test_reports_all_sources_of_drift(self):
        cases = {
            "Old.qml": ("// Kit.Page\nText { text: 'A' }", "compose the page"),
            "Raw.qml": ("Kit.Page { Button {} }", "K1 control"),
            "Insets.qml": ('AppPage { Binding { property: "spacing"; when: compact; value: 7 } }', "spacing scale"),
            "Responsive.qml": ("Kit.Page { anchors.leftMargin: wide ? K1.pad : api.dp(6) }", "spacing scale"),
            "Compact.qml": ("Kit.Page { padding: metrics.space(compact ? 5 : K1.gap) }", "spacing scale"),
            "Font.qml": ("Kit.Page { Text { font.pixelSize: 13 } }", "font role"),
            "Scale.qml": ("Kit.Page { Text { font.pixelSize: theme.px(small ? 15 : 18) } }", "font role"),
            "Move.qml": ("Kit.Page { NumberAnimation { duration: metrics.duration(185) } }", "transition"),
            "drop.cpp": ('setStyleSheet("background: rgba(116, 180, 255, 32)");', "K1 color"),
            "show.cpp": ('setStyleSheet("background: black;");', "K1 color"),
            "prompt.cpp": ("QDialog edit(this); new QFormLayout(&edit); K1::applyFont();", "K1::dialogLayout"),
            "mobile.xml": ('<Button style="@style/K1Action" android:padding="14dp"/>', "spacing scale"),
        }
        result = self.check({name: example for name, (example, _) in cases.items()})
        self.assertNotEqual(result.returncode, 0)
        for name, (_, rule) in cases.items():
            with self.subTest(name=name):
                self.assertTrue(any(name in line and rule in line for line in result.stderr.splitlines()), result.stderr)


if __name__ == "__main__":
    unittest.main()
