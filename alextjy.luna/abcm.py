"""Luna's private Smart ABC schema and reversible Fcitx5/Rime selection."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

import yaml

from abcm_group import CONFIG, PROFILE, Group, write
from luna_i18n import tr


SOURCE = Path(__file__).resolve().with_name("abcm")
ID = "luna_abcm"
SCHEMA = ID + ".schema.yaml"
INSERT = "schema_list/@before 0"
DATA = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
RIME = Path(os.getenv("FCITX_DATA_HOME") or DATA / "fcitx5") / "rime"
STATE = Path.home() / ".local/state/omarchy/luna-abcm.json"
PREFERENCES = CONFIG / "omarchy/luna-abcm.json"
DEFAULT = RIME / "default.custom.yaml"
USER = RIME / "user.yaml"
BUILD = RIME / "build"
MENU = BUILD / "default.yaml"
CACHE = (BUILD / SCHEMA, BUILD / (ID + ".prism.bin"))
SCRIPTS = {RIME / "lua" / path.name: path for path in SOURCE.glob("luna_abcm_*.lua")}


def read(path):
    if path.resolve() != path:
        raise RuntimeError(tr("Redirected settings file at {0}", path))
    return path.read_bytes().decode() if path.exists() else None


def replace(path, value, *, compiled_from=None):
    if read(path) == value:
        return
    if value is None:
        path.unlink(missing_ok=True)
    else:
        # Rime compares source timestamps against those in the compiled schema.
        modified = compiled_from.stat().st_mtime_ns if compiled_from else None
        write(path, value, modified=modified)


def digest(text):
    return hashlib.sha256((text or "").encode()).hexdigest()


def dump(data):
    return yaml.safe_dump(data, allow_unicode=True, sort_keys=False, width=120)


def mapping(text):
    # Rime treats scalars as strings. Keep literal words such as "on" and
    # "no", numeric spellings and version strings intact in user files.
    data = yaml.load(text or "", Loader=yaml.BaseLoader)
    if data is None:
        return {}
    if not isinstance(data, dict):
        raise ValueError
    return data


def defaults():
    return dict(enabled=True, schema=yaml.safe_load(read(SOURCE / SCHEMA)))


def preferences():
    source = read(PREFERENCES)
    base = defaults()
    saved = json.loads(source) if source else {}
    options = dict(enabled=saved.get("enabled", True), schema=base["schema"] | saved.get("schema", {}))
    return dict(options=options, defaults=base, revision=digest(source))


def validate(options):
    schema = options["schema"]
    for key, default in defaults()["schema"].items():
        if not isinstance(schema[key], type(default)):
            raise ValueError
    if type(options["enabled"]) is not bool or schema["schema"]["schema_id"] != ID:
        raise ValueError
    translator = schema["translator"]
    if translator["prism"] != ID or not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_.-]*", translator["dictionary"]):
        raise ValueError
    for group, keys in (("translator", ("enable_user_dict", "enable_completion")),
                        ("menu", ("page_down_cycle",)), ("abcm", ("stroke_hints", "auto_ascii"))):
        if any(type(schema[group][key]) is not bool for key in keys):
            raise ValueError
    size = schema["menu"]["page_size"]
    if type(size) is not int or not 1 <= size <= 10:
        raise ValueError
    for switch in schema["switches"]:
        if not isinstance(switch, dict) or type(switch.get("reset", 0)) is not int:
            raise ValueError
        if switch.get("name") and switch.get("reset", 0) not in (0, 1):
            raise ValueError
    modes = [item.get("name") for item in schema["switches"]]
    if any(modes.count(key) != 1 for key in ("simplification", "ascii_mode", "ascii_punct")):
        raise ValueError
    for key in ("alphabet", "initials", "delimiter"):
        if not isinstance(schema["speller"][key], str) or not schema["speller"][key]:
            raise ValueError
    for key in ("processors", "segmentors", "translators", "filters"):
        items = schema["engine"][key]
        if not isinstance(items, list) or not items or not all(isinstance(item, str) and item for item in items):
            raise ValueError
    for binding in schema["key_binder"]["bindings"]:
        if not binding["accept"] or not binding["when"]:
            raise ValueError
    composer = schema["ascii_composer"]
    if not isinstance(schema["abcm"]["keywords"], str) or not isinstance(composer["switch_key"], dict):
        raise ValueError
    if type(composer["good_old_caps_lock"]) is not bool:
        raise ValueError
    if not isinstance(schema["punctuator"]["half_shape"], dict) or not isinstance(schema["speller"]["algebra"], list):
        raise ValueError
    for pattern in schema["recognizer"]["patterns"].values():
        re.compile(pattern)


def add_schema(text):
    data = mapping(text)
    if not data:
        return INSERT, f"patch:\n  {INSERT}: {{schema: {ID}}}\n"
    patch = data.setdefault("patch", {})
    if patch == "":
        patch = data["patch"] = {}
    if not isinstance(patch, dict):
        raise ValueError
    # Rime applies this list insertion after a literal schema_list, if present.
    key = INSERT
    while key in patch:
        key += "0"
    # Keep comments, quoting and directives in a block-style customization.
    if patch:
        root = yaml.compose(text, Loader=yaml.BaseLoader)
        block = next(value for name, value in root.value if name.value == "patch")
        if not block.flow_style:
            start = block.value[0][0].start_mark
            line = f"{key}: {{schema: {ID}}}\n" + " " * start.column
            return key, text[:start.index] + line + text[start.index:]
    patch[key] = {"schema": ID}
    return key, dump(data)


def select_schema(text):
    data = mapping(text)
    data.setdefault("var", {})["previously_selected_schema"] = ID
    return dump(data)


def restore_yaml(path, original, applied, section, key):
    current = read(path)
    if current is None or current == original:
        return
    if current == applied:
        replace(path, original)
        return
    # Rime rewrites user.yaml when deploying or saving learned options.
    data = mapping(current)
    before = mapping(original)
    values = data.get(section, {})
    if values.get(key) == mapping(applied)[section][key]:
        if key in before.get(section, {}):
            values[key] = before[section][key]
        else:
            del values[key]
        if not values and section not in before:
            del data[section]
        restored = original if data == before else dump(data)
        if path == DEFAULT and data != before:
            # Keep comments and formatting added while XP was active.
            stripped = "".join(line for line in current.splitlines(keepends=True)
                               if line.strip() != f"{key}: {{schema: {ID}}}")
            if mapping(stripped) == data:
                restored = stripped
        replace(path, restored)


def compile_schema(stage, saved, changes):
    """Compile private copies. A full Rime build can move older user schemas to trash."""
    tool = shutil.which("rime_deployer")
    if not tool:
        raise RuntimeError(tr("Install fcitx5-rime and rime-luna-pinyin."))
    shared = Path(tool).resolve().parents[1] / "share/rime-data"
    for path in RIME.glob("*.yaml"):
        if path.is_file() and path != USER:
            shutil.copy2(path, stage / path.name)
    if SCHEMA in changes:
        (stage / SCHEMA).write_text(changes[SCHEMA])
    command = [tool, "--build", stage, shared]
    compiled = stage / "build"
    first = "applied_profile" not in saved
    result = None
    if first:
        (stage / DEFAULT.name).write_text(saved["applied_default"])
        result = subprocess.run(command, capture_output=True, timeout=90)
        menu = read(compiled / MENU.name)
    else:
        menu = read(MENU)
    schemas = mapping(menu).get("schema_list") or []
    if not schemas or schemas[0].get("schema") != ID:
        raise RuntimeError(tr("Rime could not deploy Smart ABC. Check the dictionary and schema rules."))
    if result is None or result.returncode:
        # Build just our scheme on edits or if another scheme failed. Unlike
        # --compile, --build reuses the precompiled system dictionary.
        custom = mapping(saved["applied_default"] if first else read(DEFAULT))
        patch = {k: v for k, v in custom.get("patch", {}).items() if k.split("/")[0] != "schema_list"}
        custom["patch"] = dict(patch, schema_list=[{"schema": ID}])
        (compiled / MENU.name).unlink(missing_ok=True)
        target = stage / DEFAULT.name
        target.write_text(dump(custom))
        if not first and DEFAULT.is_file():
            shutil.copystat(DEFAULT, target)
        result = subprocess.run(command, capture_output=True, timeout=90)
    if result.returncode or not all((compiled / path.name).is_file() for path in CACHE):
        raise RuntimeError(tr("Rime could not deploy Smart ABC. Check the dictionary and schema rules."))
    return menu


def deploy(saved, changes, group):
    if BUILD.resolve() != BUILD:
        raise RuntimeError(tr("Redirected settings file at {0}", BUILD))
    first = "applied_profile" not in saved
    RIME.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=RIME) as directory:
        stage = Path(directory)
        menu = compile_schema(stage, saved, changes)
        if first:
            if read(DEFAULT) not in (saved["default"], saved["applied_default"]):
                raise RuntimeError(tr("Smart ABC settings changed. Refresh and try again."))
            if "menu_hash" not in saved:
                if any(path.exists() or path.is_symlink() for path in CACHE):
                    raise RuntimeError(tr("Smart ABC settings changed. Refresh and try again."))
                # Rime may finish a previous deployment while the private build
                # runs. Snapshot its latest menu and user options at publication.
                saved["menu"] = read(MENU)
                saved["user"] = read(USER)
                saved["applied_user"] = select_schema(saved["user"])
                saved["profile"] = read(PROFILE)
                saved["group"] = group.read()
                if not saved["group"]:
                    raise RuntimeError(tr("Fcitx5 could not select Rime."))
            else:
                if read(USER) not in (saved["user"], saved["applied_user"]):
                    raise RuntimeError(tr("Smart ABC settings changed. Refresh and try again."))
                group.read(saved["group"]["name"])
            saved["menu_hash"] = digest(menu)
            replace(STATE, json.dumps(saved))
        for name, content in changes.items():
            current = read(RIME / name)
            if current is not None and digest(current) not in saved["files"][name]:
                raise RuntimeError(tr("Smart ABC settings changed. Refresh and try again."))
            replace(RIME / name, content, compiled_from=stage / SCHEMA if name == SCHEMA else None)
        BUILD.mkdir(exist_ok=True)
        for path in CACHE:
            (stage / "build" / path.name).replace(path)
        if first:
            replace(DEFAULT, saved["applied_default"], compiled_from=stage / DEFAULT.name)
            replace(USER, saved["applied_user"])
            replace(MENU, menu)


def restore_menu(saved):
    current = read(MENU)
    if not current:
        return
    if digest(current) == saved.get("menu_hash") and read(DEFAULT) == saved["default"]:
        replace(MENU, saved["menu"])
        return
    # Another Rime deployment may have compiled the user's later changes.
    data = mapping(current)
    schemas = data.get("schema_list", [])
    if {"schema": ID} in schemas:
        schemas.remove({"schema": ID})
        replace(MENU, dump(data))


def deactivate(saved):
    if "menu_hash" in saved:
        restore_deployment(saved)
    STATE.unlink()
    for path in (RIME / "lua", BUILD, RIME):
        if str(path) in saved["created"] and path.is_dir() and not any(path.iterdir()):
            path.rmdir()


def restore_deployment(saved):
    group = Group()
    current = group.read(saved["group"]["name"])
    profile = read(PROFILE)
    unchanged = "applied_profile" in saved and profile == saved["applied_profile"]
    if current:
        group.apply(current, saved["group"])
        if unchanged:
            replace(PROFILE, saved["profile"])
    restore_yaml(DEFAULT, saved["default"], saved["applied_default"], "patch", saved["insert"])
    restore_yaml(USER, saved["user"], saved["applied_user"], "var", "previously_selected_schema")
    restore_menu(saved)
    for path in (*SCRIPTS, RIME / SCHEMA):
        name = str(path.relative_to(RIME))
        if path.is_file() and digest(read(path)) in saved["files"].get(name, []):
            path.unlink()
    for path in CACHE:
        if path.resolve() == path:
            path.unlink(missing_ok=True)
    group.reload()


def activate(options, saved):
    files = {dest: read(source) for dest, source in SCRIPTS.items()}
    files[RIME / SCHEMA] = dump(options["schema"])
    changes = {}
    for path, content in files.items():
        name = str(path.relative_to(RIME))
        current = read(path)
        if current is not None and digest(current) not in saved.get("files", {}).get(name, []):
            raise RuntimeError(tr("Cannot replace existing files at {0}", path))
        if current != content:
            changes[name] = content
    if saved and not changes and not saved.get("pending") and all(path.is_file() for path in CACHE):
        return
    group = Group()
    if not saved:
        for path in CACHE:
            if path.exists() or path.is_symlink():
                raise RuntimeError(tr("Cannot replace existing files at {0}", path))
        default = read(DEFAULT)
        insert, applied = add_schema(default)
        saved = dict(files={}, default=default, rime_path=str(RIME), profile_path=str(PROFILE),
                     insert=insert, applied_default=applied,
                     created=[str(p) for p in (RIME, RIME / "lua", BUILD) if not p.exists()])
    for name, content in changes.items():
        saved["files"].setdefault(name, []).append(digest(content))
    saved["pending"] = True
    replace(STATE, json.dumps(saved))
    deploy(saved, changes, group)
    if "applied_profile" not in saved:
        group.apply(saved["group"], None)
        saved["applied_profile"] = read(PROFILE)
    group.reload()
    saved["files"] = {str(path.relative_to(RIME)): [digest(content)] for path, content in files.items()}
    saved.pop("pending")
    replace(STATE, json.dumps(saved))


def switch(options):
    saved = json.loads(read(STATE) or "{}")
    for key, path in (("rime_path", RIME), ("profile_path", PROFILE)):
        if saved and saved[key] != str(path):
            raise RuntimeError(tr("Redirected settings file at {0}", path))
    if options["enabled"]:
        validate(options)
        try:
            activate(options, saved)
        except Exception:
            if "applied_profile" not in saved and STATE.is_file():
                deactivate(json.loads(read(STATE)))
            raise
    elif saved:
        deactivate(saved)


def main(command):
    if command == "get":
        return preferences()
    if command == "off":
        switch({"enabled": False})
        return
    snapshot = preferences()
    current = snapshot["options"]
    if command == "on":
        switch(current)
        return
    if command != "save":
        raise ValueError
    request = json.loads(sys.stdin.readline())
    if request["revision"] != snapshot["revision"]:
        raise RuntimeError(tr("Smart ABC settings changed. Refresh and try again."))
    if not (STATE.parent / "current/theme/alextjy.luna/manifest.json").is_file():
        raise RuntimeError(tr("Switch to Omarchy XP to apply Smart ABC settings."))
    options = request["options"]
    validate(options)
    changes = {key: value for key, value in options["schema"].items()
               if value != snapshot["defaults"]["schema"].get(key)}
    try:
        switch(options)
        replace(PREFERENCES, json.dumps(dict(enabled=options["enabled"], schema=changes),
                                        ensure_ascii=False, indent=2) if changes or not options["enabled"] else None)
    except Exception:
        switch(current)
        raise
    return preferences()


if __name__ == "__main__":
    action = sys.argv[1]
    try:
        lock = Path(os.environ["XDG_RUNTIME_DIR"]) / "omarchy-luna-abcm.lock"
        with lock.open("a") as guard:
            fcntl.flock(guard, fcntl.LOCK_EX)
            result = main(action)
            if result:
                print(json.dumps(result))
    except Exception as error:
        message = str(error) if isinstance(error, RuntimeError) else tr("Could not apply Smart ABC settings. Check the configuration.")
        if action in ("get", "save"):
            print(json.dumps({"error": message}))
        else:
            print(message, file=sys.stderr)
        sys.exit(1)
