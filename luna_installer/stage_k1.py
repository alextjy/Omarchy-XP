"""Bring the desktop parts of K1 inside a private, staged shell plugin."""
from pathlib import Path
import re
import shutil
import sys


def stage(target):
    source = Path(__file__).resolve().parents[1] / "k1"
    kit = target / "k1"
    kit.mkdir(exist_ok=True)
    for part in ("qml", "controls", "fonts", "icons", "qt"):
        shutil.copytree(source / part, kit / part, dirs_exist_ok=True)
    for name in ("LICENSE", "NOTICE.md", "tokens.json", "tokens.lua"):
        shutil.copyfile(source / name, kit / name)

    # In a checkout K1 is a sibling of the application. Each installed shell
    # plugin has a private import root and must be loadable on its own.
    for directory in (target, target / "lock", target / "widgets"):
        relative = "k1/" if directory == target else "../k1/"
        for path in (*directory.glob("*.qml"), *directory.glob("*.js")):
            original = path.read_text()
            local = re.sub(r'"(?:\.\./)+k1/', '"' + relative, original)
            if local != original:
                path.write_text(local)
    # Processes launched before an upgrade can still refer to this entry point.
    if (target / "Desktop.qml").is_file():
        config = (kit / "fonts/fonts.conf").read_text()
        (target / "fonts.conf").write_text(config.replace(">.<", ">k1/fonts<"))


if __name__ == "__main__":
    stage(Path(sys.argv[1]))
