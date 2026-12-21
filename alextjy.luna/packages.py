"""Local inventory, install search and package actions for Luna."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

import appimages
from updates import SYSTEM, flatpaks, query, sources, uv_tools

from luna_i18n import plugin_description, tr


ARCH = ("Omarchy", "Pacman", "AUR")
PROTECTED_PLUGINS = {"alextjy.luna", "alextjy.luna-lock"}
NAMES = {
    "Pacman": r"[a-z0-9@_+][a-z0-9@_.+-]*",
    "AUR": r"[a-z0-9@_+][a-z0-9@_.+-]*",
    "mise": r"[a-zA-Z0-9_][\w.:+@/-]*",
    "Plugins": r"[a-zA-Z0-9][a-zA-Z0-9._-]*",
    "npm": r"(?:@[\w.-]+/)?[\w][\w.-]*",
    "uv": r"[a-zA-Z0-9][a-zA-Z0-9_.-]*",
    "Flatpak": r"[a-zA-Z_][\w-]*(?:\.[\w-]+){2,}",
}
PLUGIN_URL = r"https://[\w.-]+(?::[0-9]+)?/(?:[\w.-]+/)+[\w.-]+/?"


def valid_name(source, name):
    return bool(0 < len(name) <= 256 and ".." not in name
                and re.fullmatch(NAMES[source], name, re.ASCII))


def size_bytes(text):
    match = re.fullmatch(r"(\d+(?:\.\d+)?)\s+(B|KiB|MiB|GiB|TiB)", text)
    if match:
        unit = ("B", "KiB", "MiB", "GiB", "TiB").index(match[2])
        return round(float(match[1]) * 1024 ** unit)


def arch_packages():
    foreign = set(query("pacman", "-Qmq", empty_code=1).splitlines())
    # One bulk read also gives libalpm's reverse edges and installation reason.
    info = query("pacman", "-Qi", "--color", "never", limit=32_000_000)
    packages = {}
    providers = {}
    for block in info.split("\n\n"):
        fields = {}
        for line in block.splitlines():
            if line.startswith(" ") and fields:
                fields[key] += " " + line.strip()
            elif " : " in line:
                key, value = line.split(" : ", 1)
                key = key.strip()
                fields[key] = value
        if not fields:
            continue
        name = fields["Name"]
        source = "AUR" if name in foreign else "Pacman"
        if name in SYSTEM:
            source = "Omarchy"
        packages[name] = dict(
            source=source, name=name, version=fields["Version"], description=fields.get("Description", ""),
            size=fields.get("Installed Size", ""), automatic=fields.get("Install Reason", "").startswith("Installed as"),
            depends=fields.get("Depends On", "").split(), requiredBy=fields.get("Required By", "").split(),
            removable=source != "Omarchy" and valid_name(source, name),
        )
        package = packages[name]
        package["optionalFor"] = fields.get("Optional For", "").split()
        for field in ("requiredBy", "optionalFor"):
            if package[field] == ["None"]:
                package[field] = []
        package["sizeBytes"] = size_bytes(package["size"])
        for alias in fields.get("Provides", "").split():
            if alias != "None":
                providers.setdefault(alias.split("=")[0], []).append(name)

    for pkg in packages.values():
        # A soname and a normal dependency can refer to the same installed package.
        dependencies = []
        for spec in pkg["depends"]:
            if spec == "None":
                continue
            dep = re.split(r"[=<>]", spec, maxsplit=1)[0]
            matches = [candidate for candidate in providers.get(dep, ())
                       if pkg["name"] in packages[candidate]["requiredBy"]]
            if dep in packages:
                matches.insert(0, dep)
            dependencies.extend(matches or [spec])
        pkg["depends"] = list(dict.fromkeys(dependencies))
        yield pkg


def mise_packages():
    tools = json.loads(query("mise", "ls", "--installed", "--json", seconds=12, env={"MISE_OFFLINE": "1"}))
    for name, versions in tools.items():
        for item in versions:
            if not item.get("installed", True):
                continue
            version = item["version"]
            requested = item.get("requested_version") if item.get("active") else None
            yield dict(name=name, version=version, description=item.get("install_path", ""),
                       request=requested, removable=valid_name("mise", name) and bool(version))


def plugins(*, report_errors=True):
    root = Path.home() / ".config/omarchy/plugins"
    errors = []
    for path in sorted(root.glob("*/manifest.json")):
        name = path.parent.name
        if not valid_name("Plugins", name):
            continue
        try:
            data = json.loads(path.read_text())
            version = str(data.get("version") or "")
            checkout = (path.parent / ".git").is_dir()
            if checkout:
                version = query("git", "-C", path.parent, "rev-parse", "HEAD", seconds=5)[:10]
        except (ValueError, OSError, AttributeError) as error:
            errors.append(f"{name}: {error}")
            continue
        description = plugin_description(name, data.get("description", ""))
        yield dict(name=name, version=version, description=description,
                   updatable=checkout and data.get("id") == name,
                   removable=name not in PROTECTED_PLUGINS and data.get("id") == name)
    if errors and report_errors:
        raise ValueError("\n".join(errors))


def npm_packages():
    report = json.loads(query("npm", "ls", "--global", "--json", "--depth=1", json_code=1, seconds=15))
    if "error" in report and not report.get("dependencies"):
        raise ValueError(str(report["error"])[:240])
    for name, pkg in report.get("dependencies", {}).items():
        deps = [dep + " " + info.get("version", "") for dep, info in pkg.get("dependencies", {}).items()
                if info.get("version")]
        yield dict(name=name, version=pkg.get("version", ""), depends=deps,
                   removable=valid_name("npm", name) and not pkg.get("link"))


def flatpak_packages():
    packages = {}
    for name, version, runtime, description, _ in flatpaks():
        scope = name.partition(":")[0]
        packages[name] = dict(name=name, version=version, description=description, removable=True,
                              depends=[scope + ":" + runtime] if runtime else [], requiredBy=[])
    for pkg in packages.values():
        for dep in pkg["depends"]:
            if dep in packages:
                packages[dep]["requiredBy"].append(pkg["name"])
        yield pkg


def installed(source):
    if source in ("Pacman", "AUR"):
        yield from arch_packages()
    elif source == "Omarchy":
        development = Path(os.environ.get("OMARCHY_PATH", "/usr/share/omarchy"))
        if development != Path("/usr/share/omarchy"):
            revision = query("git", "-C", development, "rev-parse", "HEAD", seconds=5)
            yield dict(name="omarchy-dev-checkout", version=revision[:10], description=str(development))
    elif source == "mise":
        yield from mise_packages()
    elif source == "Plugins":
        yield from plugins()
    elif source == "npm":
        yield from npm_packages()
    elif source == "uv":
        for name, version, _ in uv_tools():
            yield dict(name=name, version=version, removable=valid_name(source, name))
    elif source == "Flatpak":
        yield from flatpak_packages()
    elif source == "AppImage":
        yield from appimages.installed()


def search(source, term):
    if source == "Plugins":
        if re.fullmatch(PLUGIN_URL, term, re.ASCII) and ".." not in term:
            yield dict(name=term)
    elif source in ("Pacman", "AUR"):
        if source == "Pacman":
            args = ["pacman", "-Ss", "--color", "never", "--", re.escape(term)]
        else:
            args = ["yay", "-Ssa", "--color", "never", "--doublelineresults", "--", term]
        lines = query(*args, empty_code=1, seconds=20).splitlines()
        seen = set()
        for index, line in enumerate(lines):
            match = re.match(r"^(\S+)/(\S+) (\S+)", line)
            if not match:
                continue
            repo, name, version = match.groups()
            if name in seen or name in SYSTEM or not valid_name(source, name):
                continue
            seen.add(name)
            description = lines[index + 1].strip() if index + 1 < len(lines) else ""
            yield dict(name=name, version=version, description=f"{repo} · {description}")
    elif source == "mise":
        for tool in json.loads(query("mise", "registry", "--json", seconds=10)):
            name = tool["short"]
            description = tool.get("description", "")
            if valid_name(source, name) and term.casefold() in (name + " " + description).casefold():
                yield dict(name=name, description=description)
    elif source == "npm":
        for pkg in json.loads(query("npm", "search", "--json", "--", term, seconds=20)):
            if valid_name(source, pkg["name"]):
                yield dict(name=pkg["name"], version=pkg.get("version", ""), description=pkg.get("description", ""))
    elif source == "uv" and valid_name(source, term):
        # uv has no catalogue search. Let its resolver check the exact tool name.
        yield dict(name=term)
    elif source == "Flatpak":
        text = query("flatpak", "search", "--columns=application,version,description", term, seconds=20)
        for line in text.splitlines():
            name, _, metadata = line.partition("\t")
            if valid_name(source, name):
                version, _, description = metadata.partition("\t")
                yield dict(name=name, version=version, description=description)


def collect(channel="", term=""):
    result = {name: {"items": [], "error": ""} for name in sources()}
    if term:
        if len(term) > 256 or term.startswith("-") or not term.isprintable():
            raise ValueError(tr("Invalid search"))
        selected = [channel] if channel else list(result)
        if "://" in term:
            selected = ["Plugins"] if "Plugins" in selected else []
        elif not channel:
            selected = [name for name in selected if name not in ("Plugins", "uv", "Omarchy", "AppImage")]
    else:
        selected = [name for name in result if name != "AUR"]

    def scan(source):
        rows = []
        try:
            rows.extend(search(source, term) if term else installed(source))
            if not term and source == "Pacman":
                # A package required only as an optional dependency is still in use.
                orphans = set(query("pacman", "-Qdtq", empty_code=1).splitlines())
                for row in rows:
                    row["orphan"] = row["automatic"] and row["name"] in orphans
        except (ValueError, OSError, KeyError, TypeError, AttributeError) as error:
            return source, rows, str(error)[:400]
        return source, rows, ""

    with ThreadPoolExecutor(max_workers=6) as pool:
        for source, rows, error in pool.map(scan, (name for name in selected if name in result)):
            for row in rows:
                target = row.pop("source", source)
                result[target]["items"].append(row)
            if error:
                affected = ARCH if not term and source == "Pacman" else (source,)
                for name in affected:
                    group = result[name]
                    group["error"] = "\n".join(filter(None, [group["error"], error]))
    return result


def command(action, source, name, version, inventory=None, extra=()):
    if source == "AppImage":
        program = [sys.executable, "-B", appimages.__file__, action]
        if action == "install":
            return [*program, name, version, *extra]
        if action not in ("update", "replace", "remove", "configure"):
            raise ValueError(tr("Unknown operation"))
        app = appimages.selected(name, version)
        appimages.verify(appimages.library() / app["id"], app)
        if action == "replace":
            return [*program, *extra, name, version]
        if action == "update" and (not app["source"] or app["options"]["updates"] == "file"):
            raise ValueError(tr("Use Update from file for this AppImage."))
        return [*program, name, version, *extra]
    if action not in ("install", "remove", "update") or source not in NAMES:
        raise ValueError(tr("Unknown operation"))
    if not name or len(name) > 256:
        raise ValueError(tr("Invalid package name"))
    if source == "Plugins" and action == "install":
        if not re.fullmatch(PLUGIN_URL, name, re.ASCII) or ".." in name:
            raise ValueError(tr("Expected an HTTPS Git URL"))
        return ["omarchy", "plugin", "add", name]

    # Recheck the selected installation under the update lock. Never remove a
    # replacement, a different mise version, or a namesake in another scope.
    if action != "install":
        if inventory is None:
            inventory = {}
        manager = "Pacman" if source in ARCH else source
        if manager not in inventory:
            # The browser reports each unreadable manifest. Such a plugin
            # still fails the exact selection check below if it was selected.
            rows = plugins(report_errors=False) if manager == "Plugins" else installed(manager)
            inventory[manager] = {(pkg.get("source", manager), pkg["name"], pkg["version"]): pkg
                                  for pkg in rows}
        selected = inventory[manager].get((source, name, version))
        if not selected:
            raise ValueError(tr("Cannot change {0}. Refresh the package list.", name))
        allowed = selected.get("removable")
        if action == "update":
            allowed = selected.get("updatable", allowed)
        if not allowed:
            raise ValueError(tr("Cannot change {0}. Refresh the package list.", name))
        if source == "Flatpak":
            scope, _, ref = name.partition(":")
            flag = "--" + scope if scope in ("user", "system") else "--installation=" + scope
            if not re.fullmatch(r"[\w.-]+/[\w.-]+/[\w.-]+", ref) or ref.startswith("-"):
                raise ValueError(tr("Invalid Flatpak ref"))
            return ["flatpak", "uninstall" if action == "remove" else "update", flag, ref]

    if not valid_name(source, name):
        raise ValueError(tr("Invalid package name"))
    if source in ARCH:
        if name in SYSTEM or action == "update" and source == "Pacman":
            raise ValueError(tr("Use the Omarchy system update"))
        if action == "remove":
            return ["sudo", "pacman", "-R", "--", name]
        if source == "AUR":
            return ["yay", "-S", "--aur", "--needed", "--", name]
        return ["sudo", "pacman", "-S", "--needed", "--", name]
    if source == "mise":
        if action == "install":
            return ["mise", "use", "--global", name]
        if action == "update":
            return ["mise", "upgrade", name]
        if selected.get("request"):
            return ["mise", "unuse", "--global", f"{name}@{selected['request']}"]
        return ["mise", "uninstall", f"{name}@{version}"]
    if source == "Plugins":
        return ["omarchy", "plugin", action, name]
    if source == "npm":
        verb = "uninstall" if action == "remove" else "install"
        return ["npm", verb, "--global", "--", name + ("@latest" if action == "update" else "")]
    if source == "uv":
        verb = {"install": "install", "update": "upgrade", "remove": "uninstall"}[action]
        return ["uv", "tool", verb, name]
    return ["flatpak", "install", name]


def commands(action, targets):
    """Validate the whole selection before starting any package manager."""
    if not targets:
        raise ValueError(tr("Incomplete package selection"))
    inventory = {}
    groups = {}
    seen = set()
    index = 0
    while index < len(targets):
        source = targets[index]
        # File replacements include the selected path and its identity. Network
        # updates carry the version shown when the user confirmed the plan.
        count = 3
        if source == "AppImage":
            count += {"replace": 2, "update": 1}.get(action, 0)
            if action in ("install", "configure") and index + 3 < len(targets) and targets[index + 3] == "--options":
                count += 2
            elif action == "configure":
                raise ValueError(tr("Incomplete package selection"))
        if index + count > len(targets):
            raise ValueError(tr("Incomplete package selection"))
        _, name, version, *extra = targets[index:index + count]
        index += count
        args = command(action, source, name, version, inventory, extra)
        if tuple(args) in seen:
            continue
        seen.add(tuple(args))
        # One pacman transaction can remove a library together with its users.
        # Flatpak installations have different command prefixes for each scope.
        if source in ("Pacman", "AUR", "npm", "Flatpak"):
            group = tuple(args[:-1])
        else:
            group = tuple(args)
        if group in groups:
            groups[group][1].append(args[-1])
        else:
            groups[group] = (source, args)
    return list(groups.values())


def run_actions(action, targets):
    steps = commands(action, targets)
    for index, (source, args) in enumerate(steps, 1):
        env = os.environ.copy()
        if env.get("LUNA_NON_INTERACTIVE") == "1":
            if args[0] == "sudo":
                args.insert(1, "-n")
            if source in ARCH:
                args.insert(args.index("--"), "--noconfirm")
            elif source == "Plugins":
                args.append("--yes")
            elif source == "Flatpak":
                args.insert(2, "--noninteractive")
            elif source == "mise":
                env["MISE_YES"] = "1"
        if source == "AUR":
            env.pop("GOROOT", None)
            env.pop("GOBIN", None)
        if source == "mise":
            env["MISE_MINIMUM_RELEASE_AGE"] = "0"
        if len(steps) == 1:
            os.execvpe(args[0], args, env)
        print(f"\n[{index}/{len(steps)}] {shlex.join(args)}", flush=True)
        result = subprocess.run(args, env=env)
        if result.returncode:
            sys.exit(result.returncode)


if __name__ == "__main__":
    os.chdir(Path.home())
    try:
        match sys.argv[1:]:
            case ["action", action, *targets]:
                run_actions(action, targets)
            case ["installed"]:
                print(json.dumps(collect(), ensure_ascii=False))
            case ["search", channel, term] if term.strip():
                print(json.dumps(collect(channel, term.strip()), ensure_ascii=False))
            case _:
                sys.exit(2)
    except (ValueError, OSError, KeyError, TypeError, AttributeError) as error:
        sys.exit(str(error))
