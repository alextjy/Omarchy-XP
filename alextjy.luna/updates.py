"""Check the sources used by Omarchy without changing the system sync database."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

import appimages
from luna_i18n import tr


SOURCES = ("Omarchy", "Pacman", "AUR", "mise", "Plugins")
OPTIONAL = {"npm": "npm", "uv": "uv", "Flatpak": "flatpak"}
SYSTEM = {"omarchy", "omarchy-dev"}
PACKAGE = re.compile(r"([\w@.+-]+)\s+(\S+)\s+->\s+(\S+)")


def sources():
    return (*SOURCES, *(name for name, program in OPTIONAL.items() if shutil.which(program)), "AppImage")


def query(*args, env=None, seconds=60, empty_code=None, json_code=None, limit=4_000_000):
    # timeout also terminates children (git's ssh transport, fakeroot, etc.).
    result = subprocess.run(
        ["timeout", "-k", "2", str(seconds), *args],
        stdin=subprocess.DEVNULL, capture_output=True, encoding="utf-8", errors="replace",
        env={**os.environ, "LC_ALL": "C.UTF-8", "NO_COLOR": "1", "GIT_TERMINAL_PROMPT": "0",
             "GIT_SSH_COMMAND": "ssh -oBatchMode=yes -oStrictHostKeyChecking=yes", **(env or {})},
    )
    if result.returncode == empty_code and not (result.stdout.strip() or result.stderr.strip()):
        return ""
    if result.returncode == 124:
        raise ValueError(tr("{0}: timeout ({1}s)", args[0], seconds))
    if result.returncode and not (result.returncode == json_code and result.stdout.lstrip().startswith("{")):
        message = result.stderr.strip() or result.stdout.strip() or tr("exit {0}", result.returncode)
        raise ValueError(f"{args[0]}: {message[:240]}")
    if len(result.stdout) > limit:
        raise ValueError(tr("{0}: excessive output", args[0]))
    return result.stdout.strip()


def packages(text):
    rows = []
    for line in text.splitlines():
        match = PACKAGE.fullmatch(line.strip())
        if match:
            rows.append(list(match.groups()))
        elif line.strip() and "[ignored]" not in line:
            raise ValueError(line[:240])
    return rows


def pacman_fields(info):
    for block in info.split("\n\n"):
        fields = {}
        for line in block.splitlines():
            if line.startswith(" ") and fields:
                fields[key] += " " + line.strip()
            elif " : " in line:
                key, value = line.split(" : ", 1)
                key = key.strip()
                fields[key] = value
        if fields:
            yield fields


def repository(*, details=None, errors=None):
    # The stock update indicator may be using checkupdates' default DB too.
    with tempfile.TemporaryDirectory(prefix="luna-check-") as db:
        rows = packages(query("checkupdates", "--nocolor", env={"CHECKUPDATES_DB": db}, empty_code=2))
        validate_rows(rows)
        if not rows or details is None:
            return rows
        # Read the same snapshot before checkupdates' private database disappears.
        # A name may occur in more than one repository, in priority order.
        targets = {name: version for name, _, version in rows}
        try:
            info = query("pacman", "-Si", "--dbpath", db, "--color", "never", "--", *targets,
                         seconds=12, limit=32_000_000)
        except (OSError, ValueError, subprocess.TimeoutExpired) as error:
            if errors is None:
                raise
            errors.append(str(error))
            return rows
        keys = {"Repository": "repository", "Description": "description", "Download Size": "downloadSize",
                "Installed Size": "installedSize", "URL": "website"}
        for fields in pacman_fields(info):
            name = fields.get("Name")
            if name in targets and fields.get("Version") == targets[name] and name not in details:
                details[name] = {key: fields[field] for field, key in keys.items()
                                 if fields.get(field) not in (None, "", "None") and len(fields[field]) <= 1024}
        return rows


def aur():
    # Match the exclusions in omarchy-update-aur-pkgs.
    rows = packages(query("yay", "-Qua", "--color", "never", empty_code=1))
    return [row for row in rows if row[0] not in {"gcc14", "gcc14-libs"}]


def tools():
    data = json.loads(query("mise", "outdated", "--json", env={"MISE_MINIMUM_RELEASE_AGE": "0"}))
    if not isinstance(data, dict):
        raise ValueError(tr("mise: invalid report"))
    rows = []
    for name, tool in data.items():
        if not isinstance(tool, dict) or not isinstance(tool.get("latest"), str) or not tool["latest"]:
            raise ValueError(tr("mise: missing version"))
        rows.append([name, str(tool.get("current") or "—"), tool["latest"]])
    return rows


def npm_updates():
    # npm exits 1 both for outdated packages and for errors.
    data = json.loads(query("npm", "outdated", "--global", "--json", json_code=1))
    if not isinstance(data, dict) or "error" in data and "current" not in data["error"]:
        raise ValueError(str(data)[:240])
    return [[name, pkg["current"], pkg["latest"]] for name, pkg in data.items()
            if pkg.get("current") and pkg.get("latest") and pkg["current"] != pkg["latest"]]


def uv_tools(outdated=False):
    flags = ["--outdated"] if outdated else []
    text = query("uv", "tool", "list", "--color", "never", *flags)
    for line in text.splitlines():
        if line.startswith("- "):
            continue
        match = re.match(r"^([\w.-]+) v(\S+)(?: \[latest: ([^\]]+)\])?", line)
        if not match or outdated and not match[3]:
            raise ValueError(f"uv: {line[:160]}")
        yield list(match.groups())


def flatpaks():
    # A ref can be installed in both scopes, and on several branches.
    columns = "installation,ref,version,runtime,description,active"
    for line in query("flatpak", "list", "--columns=" + columns).splitlines():
        scope, ref, version, runtime, description, commit = line.split("\t")
        yield f"{scope}:{ref}", version or commit, runtime, description, commit


def validate_rows(rows, previous=0):
    if previous + len(rows) > 10000 or any(not isinstance(field, str) or not field or len(field) > 256
                                          for row in rows for field in row):
        raise ValueError(tr("Invalid update list"))


def flatpak_updates(*, errors=None, details=None):
    installed = {name: (version, commit) for name, version, _, _, commit in flatpaks()}

    def lookup(scope):
        flag = "--" + scope if scope in ("user", "system") else "--installation=" + scope
        columns = "ref,version,commit,origin,download-size,installed-size,description"
        text = query("flatpak", "remote-ls", flag, "--updates", "--columns=" + columns)
        rows = []
        for line in text.splitlines():
            ref, version, commit, *extra = line.split("\t")
            ref = ref.removeprefix("app/").removeprefix("runtime/")
            name = f"{scope}:{ref}"
            if name in installed:
                current, active = installed[name]
                version_changed = version and version != current
                rows.append([name, current, version] if version_changed else [name, active, commit])
                if details is not None:
                    keys = ("repository", "downloadSize", "installedSize", "description")
                    details[name] = {key: value for key, value in zip(keys, extra) if value and len(value) <= 1024}
                    if not version_changed and current != active:
                        details[name]["installedVersion"] = current
        return rows

    rows = []
    for scope in sorted({name.partition(":")[0] for name in installed}):
        try:
            scoped = lookup(scope)
            validate_rows(scoped, len(rows))
            rows.extend(scoped)
        except (ValueError, OSError) as error:
            if errors is None:
                raise
            errors.append(f"{scope}: {error}")
    return rows


def checkout(path, development=False):
    def git(*args):
        return query("git", "-C", path, *args, seconds=12)

    # The plugin updater follows origin HEAD, even on a differently named branch.
    remote, ref = "origin", "HEAD"
    if development:
        branch = query("git", "-C", path, "symbolic-ref", "--quiet", "HEAD", seconds=12, empty_code=1)
        if not branch:
            return []
        upstream = git("for-each-ref", "--format=%(upstream:remotename) %(upstream:remoteref)", branch)
        if not upstream:
            return []
        remote, ref = upstream.split()
    current = git("rev-parse", "HEAD")
    target = git("ls-remote", "--exit-code", "--", remote, ref).partition("\t")[0]
    if not re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", target):
        raise ValueError(tr("git: invalid remote revision"))
    if current == target:
        return []
    # A locally ahead checkout already contains the remote commit. A new
    # remote commit will normally be absent from the local object database.
    ancestor = subprocess.run(
        ["git", "-C", path, "merge-base", "--is-ancestor", target, "HEAD"],
        env={**os.environ, "GIT_NO_LAZY_FETCH": "1"}, stderr=subprocess.DEVNULL, timeout=5,
    )
    if ancestor.returncode == 0:
        return []
    return [["omarchy-dev-checkout" if development else path.name, current[:10], target[:10]]]


def check(automatic=False):
    result = {name: {"items": [], "error": ""} for name in sources()}
    details = {name: {} for name in result}
    errors = {name: [] for name in result}
    root = Path.home() / ".config/omarchy/plugins"
    development = Path(os.environ.get("OMARCHY_PATH", "/usr/share/omarchy"))
    deadline = time.monotonic() + 60

    def plugin(path):
        try:
            if time.monotonic() > deadline:
                raise ValueError(tr("timeout"))
            return checkout(path)
        except (ValueError, OSError, subprocess.TimeoutExpired) as error:
            raise ValueError(f"{path.name}: {error}") from error

    with ThreadPoolExecutor(max_workers=8) as pool:
        jobs = [("Pacman", pool.submit(repository, details=details["Pacman"], errors=errors["Pacman"])),
                ("AUR", pool.submit(aur)), ("mise", pool.submit(tools))]
        images = pool.submit(appimages.check, automatic, details=details["AppImage"])
        for name, scan in (("npm", npm_updates), ("uv", lambda: list(uv_tools(True)))):
            if name in result:
                jobs.append((name, pool.submit(scan)))
        if "Flatpak" in result:
            jobs.append(("Flatpak", pool.submit(flatpak_updates, errors=errors["Flatpak"], details=details["Flatpak"])))
        if development != Path("/usr/share/omarchy"):
            jobs.append(("Omarchy", pool.submit(checkout, development, True)))
        for path in sorted(root.glob("*/.git")):
            if path.is_dir() and not path.parent.name.startswith("."):
                jobs.append(("Plugins", pool.submit(plugin, path.parent)))

        for source, job in jobs:
            try:
                rows = job.result()
                if source not in ("Pacman", "Flatpak"):
                    validate_rows(rows)
                for row in rows:
                    name = "Omarchy" if source == "Pacman" and row[0] in SYSTEM else source
                    result[name]["items"].append(row)
            except (ValueError, TypeError, AttributeError, OSError, subprocess.TimeoutExpired) as error:
                errors[source].append(str(error))
        result["AppImage"] = images.result()
    errors["Omarchy"].extend(errors["Pacman"])
    # Keep the three-column rows consumed by the shell and existing session reports.
    for source, group in result.items():
        if errors[source]:
            group["error"] = "\n".join(errors[source])[:1000]
        metadata = details["Pacman" if source == "Omarchy" else source]
        if metadata and group["items"]:
            group["details"] = [metadata.get(row[0], {}) for row in group["items"]]
    return result


if __name__ == "__main__":
    os.chdir(Path.home())
    print(json.dumps(check(sys.argv[1:] == ["--auto-update-appimages"]), ensure_ascii=False))
