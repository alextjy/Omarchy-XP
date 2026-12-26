"""Check the K1 components and optional client UI directories using only Python."""
import argparse
import os
from pathlib import Path
import re

KIT = Path(__file__).resolve().parent
SOURCE = {".qml", ".js", ".cpp", ".hpp", ".h", ".css", ".qss", ".html", ".xml", ".java"}
EXCLUDED = {".git", ".gradle", ".work", "build", "node_modules", "tests", "vendor"}
DEFINITIONS = {
    KIT / "qt/k1.h", KIT / "qml/Tokens.js", KIT / "android/src/design/k1/K1Tokens.java",
    KIT / "android/res/values/k1.xml", KIT / "icons/pearl.js",
}

# Borders, focus rings and the inner bevel are 1–3 logical pixels. Actual
# layout spacing comes from named tokens. QSS only accepts resolved numbers.
METRIC = r"(?:\w*[mM]argins?|\w*[pP]adding|\w*[sS]pacing|gap)"
LAYOUT = re.compile(rf'(?:\b{METRIC}|property:\s*"(?:anchors\.)?{METRIC}";(?:\s*when:\s*[^;]+;)?\s*value)'
                    r'\s*:\s*([^,;{}]+)')
LAYOUT_VALUE = re.compile(r'(?:^|[?:])\s*(?:-?[\w.]+\.(?:space|dp)\(\s*)?-?(\d+(?:\.\d+)?)\b')
CSS = re.compile(r"\b(?:padding|gap|margin)(?:-\w+)?:\s*([^;{}]*px)")
QT = re.compile(r"\b(?:setContentsMargins|setSpacing|addSpacing|setHorizontalSpacing|setVerticalSpacing"
                r"|setMargins|setPadding|setCompoundDrawablePadding)\(([^)]*)\)")
ANDROID = re.compile(r'\bandroid:(?:\w*[pP]adding|layout_margin)\w*="(-?\d+)dp"')
PAINT = re.compile(r"(?<!\w)#[a-fA-F\d]{6}(?:[a-fA-F\d]{2})?\b|0x(?:ff|FF)[0-9a-fA-F]{6}\b"
                   r"""|["']#[a-fA-F\d]{3,4}["']"""
                   r"""|\b(?:color|background|fill|stroke|foreground)\s*:\s*["']?(?:#[a-fA-F\d]{3,4}|black|white|red|green|blue)\b"""
                   r"|\b(?:rgb|hsl|hsv)a?\(\s*[.\d]|Color\.(?:argb|rgb)\("
                   r"|\bQColor(?:\s+\w+)?\s*[({]\s*\d+,\s*\d+,\s*\d+")
FONT = re.compile(r"""font\.family:\s*["']|\b(?:QFont|setFamily|Typeface\.create)\(\s*"|font-family:\s*["']?[A-Z]"""
                  r'|\b(?:font\.(?:pixel|point)Size|minimumPixelSize|pixels)\s*:\s*'
                  r'(?:\d|[^;{}\n]*?(?:\.(?:dp|px|space)\(|[?:])\s*\d)'
                  r'|android:textSize="\d|set(?:Pixel|Point)Size\(\d|font-size:\s*\d|K1::(?:monoFont|readingFont|font)\(\d')
MOTION = re.compile(r"\bduration:\s*(?:[\w.]+\.duration\()?[1-9]\d*|setDuration\(\s*[1-9]\d*|\b(?:FastBlur|GaussianBlur|SpringAnimation)\b"
                    r"|Easing\.\w*(?:Bounce|Elastic|Back)\b")
CONTROL = re.compile(r"(?<![\w.])(?:TextField|TextArea|Button|RadioButton|CheckBox|CheckDelegate|Switch|ToolButton"
                     r"|ScrollBar|Slider|ComboBox)\s*\{")
DIALOG_LAYOUT = re.compile(r"\bnew\s+Q(?:Form|Grid|[VH]Box)Layout\s*\(\s*&\s*(\w+)\s*\)")

# A newly added page must use the kit even when it happens to have no
# literal colors or spacing. Logic-only files need no visual dependency.
SURFACES = {
    ".qml": (re.compile(r"\b(?:Rectangle|Text|Label|TextInput|TextEdit|ListView|ColumnLayout|RowLayout"
                        r"|GridLayout|AbstractButton|ComboBox|Button|Pane|TabBar|ToolBar|Page|GroupBox|StackView)\s*\{"),
             re.compile(r"\b(?:Kit|K1)\.")),
    ".cpp": (re.compile(r"\b(?:new |: )Q(?:TabWidget|PushButton|CheckBox|Label|TreeWidget|FormLayout"
                        r"|VBoxLayout|HBoxLayout|LineEdit|ToolButton|TableView|ListView|ComboBox|SpinBox)\b"),
             re.compile(r'\bK1::|#include "k1_widgets\.h"')),
    ".java": (re.compile(r"\b(?:setContentView|new (?:TextView|Button|ImageView|EditText|CheckBox|ScrollView))\s*\("),
              re.compile(r"\bK1\w*\.")),
    ".xml": (re.compile(r"<(?:TextView|EditText|Button|ImageButton|ImageView|ListView|Switch|GridView"
                        r"|CheckBox|RadioButton|Spinner|SeekBar)\b"),
             re.compile(r"@(?:style/K1|\w+/k1_)")),
}


def invalid_spacing(line):
    for declaration in CSS.findall(line):
        if any(int(value) % 4 for value in re.findall(r"(?<![%\d])(\d+)px", declaration)):
            return True
    for arguments in QT.findall(line):
        if any(abs(int(value)) > 3 for value in arguments.split(",") if re.fullmatch(r"\s*-?\d+\s*", value)):
            return True
    for expression in LAYOUT.findall(line):
        if any(float(value) > 3 for value in LAYOUT_VALUE.findall(expression)):
            return True
    return any(abs(int(n)) > 3 for n in ANDROID.findall(line))


def check_surface(path, in_kit, adapters):
    if path in DEFINITIONS:
        return
    source = path.read_text()
    dialogs = set()
    if not in_kit and path.suffix in SURFACES:
        visual, reference = SURFACES[path.suffix]
        body = re.sub(r"^\s*//[^\n]*|/\*.*?\*/|<!--.*?-->", "", source, flags=re.M | re.S)
        if path.suffix == ".cpp":
            dialogs = set(re.findall(r"\bQDialog\s+(\w+)\s*[(;{]", body))
        if visual.search(body) and not reference.search(body) and not any(item.search(body) for item in adapters):
            yield f"{path}: compose the page with K1 or a host adapter"
    for number, line in enumerate(source.splitlines(), 1):
        if line.lstrip().startswith(("//", "<!--")):
            continue
        if PAINT.search(line):
            message = "use a K1 color"
        elif FONT.search(line):
            message = "use a K1 font role"
        elif invalid_spacing(line):
            message = "use the K1 spacing scale"
        elif MOTION.search(line) and "PauseAnimation" not in line:
            message = "use a K1 transition"
        elif path.suffix == ".qml" and not in_kit and CONTROL.search(line):
            message = "use the K1 control or its host adapter"
        elif path.suffix == ".cpp" and not in_kit and "new QTabWidget" in line:
            message = "use K1::pages()"
        elif dialogs and dialogs.intersection(DIALOG_LAYOUT.findall(line)):
            message = "use K1::dialogLayout() or K1::toolLayout()"
        else:
            continue
        yield f"{path}:{number}: {message}"


def check_tree(root, adapters):
    if not root.is_dir():
        yield f"Missing UI directory: {root}"
        return
    for directory, subdirs, files in os.walk(root):
        folder = Path(directory)
        subdirs[:] = sorted(name for name in subdirs if name not in EXCLUDED and (folder / name).resolve() != KIT)
        for name in sorted(files):
            path = folder / name
            if path.suffix in SOURCE:
                yield from check_surface(path, root == KIT, adapters)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ui", type=Path, nargs="*", help="additional application UI directories")
    parser.add_argument("--adapter", action="append", default=[],
                        help="an application component prefix or an included adapter header")
    args = parser.parse_args()
    adapters = []
    for name in args.adapter:
        if not re.fullmatch(r"[A-Za-z_]\w*(?:\.h(?:pp)?)?", name):
            parser.error(f"Invalid adapter {name!r}")
        if "." in name:
            adapters.append(re.compile(r'#include\s*"' + re.escape(name) + '"'))
        else:
            adapters.append(re.compile(r"\b" + re.escape(name) + r"[A-Z]\w*\s*\{"))
    roots = [KIT, *(path for path in args.ui if path.resolve() != KIT)]
    errors = [error for root in roots for error in check_tree(root, adapters)]
    if errors:
        raise SystemExit("\n".join(errors))


if __name__ == "__main__":
    main()
