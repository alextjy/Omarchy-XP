"""Resolve Luna rules from the foreground window, without storing browsing or typing history."""
from pathlib import Path
import re
from urllib.parse import urlsplit

BROWSER = re.compile(r"(?:.*\.)?(?:(?:google-)?chrome|chromium|firefox|librewolf|zen|brave"
                     r"|vivaldi|microsoft-edge|opera|helium|floorp)(?:[-.](?:stable|browser|origin|beta|dev|esr|nightly))*", re.I)
TERMINAL = re.compile(r"(?:.*\.)?(?:foot|kitty|alacritty|wezterm|ghostty|konsole|terminal)|TUI\..+|org\.omarchy\..+", re.I)
WEBAPP = re.compile(r"^(?:chrome|chromium|brave|msedge)-([a-z0-9.-]+)_(_.*?)-(?:Default|Profile.*)$", re.I)


def foreground_program(pid):
    """A local PTY's foreground process group identifies its job, even at a shell prompt."""
    if pid <= 0:
        return ""
    groups = set()
    try:
        for children in Path(f"/proc/{pid}/task").glob("*/children"):
            for child in children.read_text().split():
                try:
                    # stat fields 7 and 8 are tty_nr and tpgid. comm can contain ')'.
                    fields = Path(f"/proc/{child}/stat").read_text().rsplit(")", 1)[1].split()
                    if int(fields[4]) and int(fields[5]) > 0:
                        groups.add(int(fields[5]))
                except (OSError, ValueError, IndexError):
                    continue
        # A terminal server may host several panes or tabs. Never guess which is active.
        if len(groups) == 1:
            return Path(f"/proc/{groups.pop()}/comm").read_text().strip()
    except OSError:
        pass
    return ""


def browser_url(pid):
    """Query the visible top-level document only. Do not traverse page contents."""
    if pid <= 0:
        return ""
    try:
        import gi
        gi.require_version("Atspi", "2.0")
        from gi.repository import Atspi, GLib
    except (ImportError, ValueError):
        return ""
    try:
        if Atspi.init() not in (0, 1):
            return ""
        Atspi.set_timeout(100, 200)
        desktop = Atspi.get_desktop(0)
        if not desktop:
            return ""
        for index in range(desktop.get_child_count()):
            app = desktop.get_child_at_index(index)
            if not app or app.get_process_id() != pid:
                continue
            for i in range(app.get_child_count()):
                window = app.get_child_at_index(i)
                if not window or not window.get_state_set().contains(Atspi.StateType.ACTIVE):
                    continue
                queue = [window]
                for node in queue:
                    if node.get_role() == Atspi.Role.DOCUMENT_WEB:
                        if node.get_state_set().contains(Atspi.StateType.SHOWING):
                            attributes = node.get_document_attributes() or {}
                            return attributes.get("URI") or attributes.get("DocURL") or ""
                        continue
                    if node.get_role() in (Atspi.Role.TOOL_BAR, Atspi.Role.MENU_BAR, Atspi.Role.PAGE_TAB_LIST):
                        continue
                    for j in range(min(node.get_child_count(), 128 - len(queue))):
                        child = node.get_child_at_index(j)
                        if child:
                            queue.append(child)
                return ""
    except (GLib.Error, AttributeError):
        pass
    return ""


def site_address(url):
    try:
        address = urlsplit(url)
        if address.scheme in ("https", "http") and address.hostname:
            return address.hostname.encode("idna").decode().lower().rstrip("."), address.path
    except ValueError:
        pass
    return "", ""


def matches_site(pattern, host, path):
    domain, _, prefix = pattern.partition("/")
    return (host == domain or host.endswith("." + domain)) and (
        not prefix or path == "/" + prefix or path.startswith("/" + prefix + "/"))


def resolve(window, rules):
    app = window.get("app", "")
    pid = window.get("pid", 0)
    title = window.get("title", "").casefold()
    webapp = WEBAPP.match(app)
    host, path = "", ""
    program = ""
    interval = 0
    kinds = {rule["kind"] for rule in rules}
    if "site" in kinds and webapp:
        host, path = webapp[1].lower(), webapp[2].replace("_", "/")
    elif "site" in kinds and BROWSER.fullmatch(app):
        host, path = site_address(browser_url(pid))
        # Navigation can preserve the document title (notably in single-page apps).
        interval = 1200
    elif "program" in kinds and (window.get("terminal") or TERMINAL.fullmatch(app)):
        program = foreground_program(pid)
        interval = 600

    matches = []
    for rule in rules:
        kind, match = rule["kind"], rule["match"]
        if kind == "site" and matches_site(match, host, path):
            matches.append((3, len(match.partition("/")[0]), len(match), rule))
        elif kind == "program" and match == program:
            matches.append((3, 0, 0, rule))
        elif kind == "title" and match.casefold() in title:
            matches.append((2, 0, len(match), rule))
        elif kind == "app" and match == app:
            matches.append((1, 0, 0, rule))
    rule = max(matches, key=lambda match: match[:3])[-1] if matches else None
    return rule, interval
