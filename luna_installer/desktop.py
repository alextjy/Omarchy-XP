"""Omarchy paths, activation checks and reversible desktop integration."""
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import time

from . import copy_file, digest, read_json, run, write_json, tr


terminal_configs = ("ghostty.conf", "kitty.conf", "foot.ini", "alacritty.toml")
skill_name = "omarchy-xp-computer-use"
payload = ("k1", "alextjy.luna", "colors.toml", "shell.toml", "chromium.theme",
           *terminal_configs, "backgrounds", "preview.png", "luna-bar", "luna-lock",
           "luna_installer", "luna", "skills", "install.sh", "VERSION", "LICENSE", "THIRD_PARTY.md")


def frame_loaded(plugins):
    return isinstance(plugins, list) and any(
        isinstance(item, dict) and item.get("name") == "luna-frame" and item.get("version") == "1.7"
        for item in plugins)


def verify_frame():
    # A compositor reload is queued. Check the library that actually loaded.
    instance = [] if os.environ.get("HYPRLAND_INSTANCE_SIGNATURE") else ["--instance", "0"]
    for _ in range(20):
        loaded = json.loads(run("hyprctl", *instance, "-j", "plugin", "list", capture=True))
        if frame_loaded(loaded):
            return
        time.sleep(0.1)
    raise RuntimeError(tr("Hyprland did not load the Luna frame. Check hyprctl configerrors."))


def taskbar_active(bar, plugin):
    # Only the primary horizontal taskbar registers the IPC target.
    widgets = (item for section in bar.get("layout", {}).values() for item in section)
    return bar.get("position") not in ("left", "right") and any(
        isinstance(item, dict) and item.get("id") == plugin and item.get("taskbar") for item in widgets)


def verify_taskbar(bar, plugin):
    if not taskbar_active(bar, plugin):
        return
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        reply = subprocess.run(["omarchy-shell", plugin, "ping"], text=True, capture_output=True)
        if reply.returncode == 0 and reply.stdout.strip() == "ok":
            return
        time.sleep(0.2)
    raise RuntimeError(tr("Omarchy Shell did not load the Luna taskbar."))


class Desktop:
    def __init__(self, source, home):
        self.source = source
        self.home = home
        self.state = home / ".local/state/omarchy"
        state = Path(os.getenv("XDG_STATE_HOME") or home / ".local/state")
        self.chooser_record = state / "omarchy/luna-file-chooser.json"
        config = home / ".config/omarchy"
        self.launcher = home / ".local/bin/omarchy-xp"
        self.skill = home / ".agents/skills" / skill_name
        self.skills = (self.skill, self.skill.with_name("omarchy-xp"))
        self.shell = config / "shell.json"
        self.theme = config / "themes/omarchy-xp"
        self.plugin = config / "plugins/alextjy.luna"
        self.lock = config / "plugins/alextjy.luna-lock"
        self.hook = config / "hooks/theme-set.d/luna-bar"
        self.cua_hooks = {event: config / f"hooks/{event}.d/zz-omarchy-xp-cua"
                          for event in ("post-update", "post-boot", "theme-set")}
        self.toggle = self.state / "toggles/hypr/zz-alextjy-luna.lua"
        self.wallpaper = self.state / "current/background"
        self.reminder = self.state / "theme-backgrounds/omarchy-xp"

    def refresh_frame(self, journal, info):
        """Prepare a matching module without touching the loaded one or the rollback plan."""
        current = self.state / "luna-frame/current"
        tracked = info.get("original", {}) | info.get("changes", {})
        key = journal.relative(current)
        if key not in tracked:
            return False
        if current.resolve() != current or digest(current) != tracked[key]:
            raise RuntimeError(tr("Kept user change at {0}", current))
        installed = current.read_text().strip()
        pattern = r"luna-[0-9.]+-[a-f0-9]{16}\.so"
        if not re.fullmatch(pattern, installed):
            raise RuntimeError(tr("Invalid theme resource at {0}", current))
        frame = self.plugin / "frame"
        inputs = [frame / "build", frame / "frame.cpp", *frame.glob("*.hpp")]
        # Existing installations may still have the pre-K1 self-contained frame.
        kit = self.plugin / "k1/qt"
        assets = kit.parent / "controls"
        for path in (kit / "k1.h", kit / "zoom.hpp", assets / "frame.png",
                     assets / "buttons.png", assets / "gesture-buttons.png"):
            if path.exists() or journal.relative(path) in tracked:
                inputs.append(path)
        for source in inputs:
            if not source.is_file() or source.resolve() != source or digest(source) != tracked.get(journal.relative(source)):
                raise RuntimeError(tr("Kept user change at {0}", source))
        cache = journal.directory / "frames" / installed
        if cache.resolve() != cache or any(p.is_symlink() for p in cache.glob("*")):
            raise RuntimeError(tr("Redirected installation path at {0}", cache))
        build = ["bash", frame / "build"]
        expected = run(*build, "--name", capture=True).strip()
        if not re.fullmatch(pattern, expected):
            raise RuntimeError(tr("Invalid theme resource at {0}", frame))
        selection = cache / "current"
        if expected == installed:
            if not selection.exists():
                return False
            selection.unlink()
        elif selection.is_file() and selection.read_text().strip() == expected and (cache / expected).is_file():
            return False
        else:
            run(*build, cache)
        return True

    def current_theme(self):
        return (self.state / "current/theme.name").read_text().strip()

    def lock_enabled(self):
        plugins = json.loads(run("omarchy", "plugin", "list", "--json", capture=True))
        return any(item["id"] == self.lock.name and item.get("enabled") for item in plugins)

    def set_theme(self, name):
        from .computer_use import theme_environment

        same = self.current_theme() == name and self.wallpaper.exists()
        with theme_environment(os.environ) as options:
            run("omarchy", "theme", "set", name, **options, OMARCHY_THEME_SKIP_BACKGROUND="1" if same else "0")
        if self.current_theme() != name:
            raise RuntimeError(tr("Omarchy could not activate {0}", name))

    def paths(self):
        roots = [self.launcher, self.plugin, self.lock, self.hook, *self.cua_hooks.values(), self.state / "luna-frame",
                 self.state / "luna-files", self.toggle, self.reminder]
        if self.source != self.theme:
            roots.append(self.theme)
        return roots

    def remember_desktop(self, journal, paths, previous):
        current = self.current_theme()
        last_background = self.reminder.with_name(current)
        info = journal.begin(paths, self.shell, previous, theme=current,
                             version=(self.source / "VERSION").read_text().strip(),
                             watched={self.reminder, last_background},
                             background=str(self.wallpaper.resolve()), lock=self.lock_enabled(),
                             desktop=(self.home / "Desktop").exists(), upgrade=bool(previous),
                             chooser_active=self.chooser_record.exists())
        if previous:
            # Both copies are merged with the old tree on upgrade. Retire
            # only files written by Luna, including the old PATH wrapper.
            for root in (self.plugin / "boot", self.theme / "alextjy.luna/boot"):
                self.retire_cover(journal, info, previous, root)
        # Omarchy records the outgoing theme's background just before staging.
        if self.wallpaper.is_file():
            name = journal.relative(last_background)
            expected = hashlib.sha256((info["background"] + "\n").encode()).hexdigest()
            if info["original"].get(name) != expected:
                info["changes"][name] = expected
        config = Path(os.environ.get("XDG_CONFIG_HOME") or self.home / ".config")
        data = Path(os.environ.get("XDG_DATA_HOME") or self.home / ".local/share")
        for directory in (config / "fcitx5/conf", data / "fcitx5/themes", data / "applications",
                          data / "dbus-1/services", config / "glib-2.0/settings",
                          data / "xdg-desktop-portal/portals", config / "xdg-desktop-portal",
                          self.chooser_record.parent):
            while directory.is_relative_to(self.home) and not directory.exists():
                info["parents"].append(journal.relative(directory))
                directory = directory.parent
        journal.save(info)
        return info

    def retire_cover(self, journal, info, previous, root):
        if not root.is_dir() or root.resolve() != root:
            return
        for path in [*sorted(root.rglob("*"), reverse=True), root]:
            name = journal.relative(path)
            expected = previous["changes"].get(name)
            if not expected or digest(path) != expected or journal.staged(path).exists():
                continue
            if expected == "dir":
                if any(journal.relative(child) not in info["changes"] for child in path.iterdir()):
                    continue
            else:
                copy_file(path, journal.backup / name)
            info["original"][name] = expected
            info["changes"][name] = None

    def check_integrations(self, info):
        # Omarchy follows an existing dotfiles link for shell.json. Remember
        # that destination and never follow a replacement during recovery.
        if info and str(self.shell.resolve()) != info.get("shell_path", str(self.shell)):
            raise RuntimeError(tr("Shell configuration moved at {0}", self.shell))
        helpers = ("icons.py", "sound.py", "abc.py", "abcm.py", "abcm_group.py", "layout.py", "files/integration.py",
                   "luna_i18n.py", "luna_state.py")
        for path in (self.hook, self.lock, self.plugin, self.reminder, self.toggle,
                     *(self.plugin / name for name in helpers)):
            if path.resolve() != path:
                raise RuntimeError(tr("Redirected desktop integration at {0}", path))

    def preflight(self, roots, info):
        self.check_integrations(info)
        for path in roots:
            if path.resolve() != path:
                raise RuntimeError(tr("Redirected installation path at {0}", path))
        if self.launcher.exists() and str(self.launcher.relative_to(self.home)) not in info.get("changes", {}):
            raise RuntimeError(tr("Unrelated command at {0}", self.launcher))
        for skill in self.skills:
            if skill not in roots or not skill.exists():
                continue
            if str(skill.relative_to(self.home)) not in info.get("changes", {}):
                raise RuntimeError(tr("Kept user change at {0}", skill))
            if not skill.is_dir() or any(p.is_symlink() for p in skill.rglob("*")):
                raise RuntimeError(tr("Invalid theme resource at {0}", skill))
        for directory in (self.plugin, self.lock):
            if directory.exists() and read_json(directory / "manifest.json").get("id") != directory.name:
                raise RuntimeError(tr("Unrelated plugin at {0}", directory))
            if any(child.is_symlink() for child in directory.rglob("*")):
                raise RuntimeError(tr("Linked resource in {0}", directory))
        if self.hook.exists() and self.plugin.name not in self.hook.read_text():
            raise RuntimeError(tr("Unrelated theme hook at {0}", self.hook))
        for hook in self.cua_hooks.values():
            if hook.exists() and str(hook.relative_to(self.home)) not in info.get("changes", {}):
                raise RuntimeError(tr("Unrelated theme hook at {0}", hook))
        for name in payload:
            source = self.source / name
            if not source.exists() or source.is_symlink() or (
                    source.is_dir() and any(p.is_symlink() for p in source.rglob("*"))):
                raise RuntimeError(tr("Invalid theme resource at {0}", source))
            target = self.theme / name
            if target.is_symlink() or (source.is_dir() and any(p.is_symlink() for p in target.rglob("*"))):
                raise RuntimeError(tr("Linked resource in {0}", target))

    def prepare(self, journal, cache, *, register_skill=False):
        """Build into a private mirror of the destinations before touching the desktop."""
        if self.source != self.theme:
            for name in payload:
                source, dest = self.source / name, journal.staged(self.theme / name)
                if source.is_dir():
                    shutil.copytree(source, dest, ignore=shutil.ignore_patterns(
                        "__pycache__", "*.pyc", "liblunacapture.so", "liblunascroll.so"))
                else:
                    copy_file(source, dest)
        launcher = journal.staged(self.launcher)
        launcher.parent.mkdir(parents=True, exist_ok=True)
        launcher.write_text('#!/bin/sh\nexec "$HOME/.config/omarchy/themes/omarchy-xp/luna" "$@"\n')
        launcher.chmod(0o755)
        if register_skill:
            for skill in self.skills:
                shutil.copytree(self.source / "skills" / skill.name, journal.staged(skill))
        for event, path in self.cua_hooks.items():
            hook = journal.staged(path)
            hook.parent.mkdir(parents=True, exist_ok=True)
            hook.write_text('#!/bin/bash\n'
                            f'exec "$HOME/.local/bin/omarchy-xp" cua --restore-input {event}\n')
            hook.chmod(0o755)
        plugin = journal.staged(self.plugin)
        run("bash", self.source / "luna-bar", "prepare", plugin, journal.staged(self.state),
            cache, LUNA_REQUIRE_FRAME="1")
        run("bash", self.source / "luna-lock", "prepare", journal.staged(self.lock))
        if (self.theme / ".git").is_dir():
            for name in terminal_configs:
                copy_file(self.source / name, plugin / "terminal" / name)
        copy_file(self.source / "luna-bar", journal.staged(self.hook))
        copy_file(plugin / "luna.lua", journal.staged(self.toggle))

    def taskbar_updated(self, info):
        # The QML engine can keep an imported component or native library
        # alive across reloadPlugins, including when rolling back an upgrade.
        if info["theme"] != self.theme.name or not info["lock"]:
            return False
        prefix = str(self.plugin.relative_to(self.home)) + "/"
        return any(name.startswith(prefix) and not name.startswith((prefix + "tests/", prefix + "boot/"))
                   and name.endswith((".qml", ".js", ".so"))
                   for name in info["changes"])

    def activate(self, journal, info):
        for name, applied in info["changes"].items():
            target = self.home / name
            if applied is None:
                if target.resolve() != target or digest(target) != info["original"][name]:
                    raise RuntimeError(tr("Local edits at {0}. Kept the previous installation.", target))
                if target.is_dir():
                    target.rmdir()
                else:
                    target.unlink()
                continue
            if not any(target.is_relative_to(root) for root in (
                    self.launcher, self.theme, *self.skills, *self.cua_hooks.values(),
                    self.state / "luna-frame", self.state / "luna-files")):
                continue
            if applied == "dir":
                target.mkdir(parents=True, exist_ok=True)
            else:
                copy_file(journal.staged(target), target)
        run("bash", self.source / "luna-bar", "enable", journal.staged(self.plugin))
        run("bash", self.source / "luna-lock", "enable", journal.staged(self.lock),
            LUNA_RESTART_SHELL="1" if self.taskbar_updated(info) else "0")
        self.set_theme(self.theme.name)
        # The theme command logs hook failures but still exits successfully.
        run("bash", self.hook, self.theme.name)
        config = read_json(self.shell)
        layout = config.get(self.plugin.name, {})
        if digest(self.toggle) != digest(self.plugin / "luna.lua") or layout.get("layoutVersion") != 4:
            raise RuntimeError(tr("Luna theme hook did not finish"))
        if not self.lock_enabled():
            raise RuntimeError(tr("Luna lock plugin did not load"))
        verify_taskbar(config.get("bar", {}), self.plugin.name)
        verify_frame()

    def restore_input(self):
        # Rime and PyYAML must still be available when restoring the previous schema.
        if (self.state / "luna-abcm.json").exists() and (self.plugin / "abcm.py").is_file():
            run("python3", "-B", self.plugin / "abcm.py", "off")

    def deactivate(self, journal, info):
        """Undo integrations before their executables and assets are removed."""
        previous = info["theme"]
        current_theme = self.current_theme()
        active = current_theme == self.theme.name
        restore = info.setdefault("restore_theme", active) and current_theme in (previous, self.theme.name)
        journal.save(info)
        saved = read_json(journal.shell)
        running = read_json(self.shell)
        old_layout = active and previous == self.theme.name and self.plugin.name in saved and "bar" in saved
        if old_layout:
            old_bar = saved["bar"]
            staged = (old_bar if info.get("upgrade") else running.get(self.plugin.name, {}).get("applied"))
            if staged and running.get("bar") != staged:
                layout = runpy.run_path(str(self.source / "alextjy.luna/layout.py"))
                old_bar = layout["merge_edits"](old_bar, staged, running.get("bar", {}))
        running_lock = self.lock_enabled()
        if not info["lock"] and running_lock:
            run("bash", self.source / "luna-lock", "disable")
        if not old_layout and (self.plugin / "layout.py").exists():
            run("bash", self.source / "luna-bar", "disable", LUNA_KEEP_HOOK="1")
        elif old_layout and not info.get("chooser_active") and self.chooser_record.exists():
            # A rollback to a running, pre-FileChooser release skips disable.
            # Retire the new backend while its registration helper still exists.
            run("python3", "-B", self.plugin / "files/integration.py", "chooser-off")
        if active and restore and previous != self.theme.name:
            self.set_theme(previous)
        # Omarchy writes a wallpaper reminder when leaving XP. The hook
        # removes its own toggle. Both are expected lifecycle transitions.
        if not old_layout and self.reminder.is_file() and not self.reminder.is_symlink():
            selected = Path(self.reminder.read_text().strip())
            if selected.parent in (self.state / "current/theme/backgrounds", self.theme / "backgrounds"):
                info["changes"][journal.relative(self.reminder)] = digest(self.reminder)
        if not self.toggle.exists() and journal.relative(self.toggle) in info["changes"]:
            info["changes"][journal.relative(self.toggle)] = None
        journal.save(info)
        previous_lock = journal.snapshot([self.lock]) if info["lock"] and running_lock else None
        journal.restore(info)
        if active and previous == self.theme.name:
            self.set_theme(previous)
        background = Path(info["background"])
        if restore and background.is_file() and self.wallpaper.resolve() != background:
            run("omarchy", "theme", "bg", "set", background)

        if old_layout:
            current = read_json(self.shell)
            current[self.plugin.name] = saved[self.plugin.name]
            current["bar"] = old_bar
            if running.get("dock", {}).get("visibility") == "off":
                current.setdefault("dock", {})["visibility"] = saved.get("dock", {}).get("visibility", "off")
            write_json(self.shell.resolve(), current)
        self.restore_shell(journal, saved)
        desktop = self.home / "Desktop"
        if not info["desktop"] and desktop.is_dir() and not desktop.is_symlink() and not any(desktop.iterdir()):
            desktop.rmdir()
        if previous_lock and (self.taskbar_updated(info) or previous_lock != journal.snapshot([self.lock])):
            run("omarchy", "restart", "shell")
        else:
            run("omarchy-shell", "shell", "reloadConfig")
            run("omarchy-shell", "shell", "reloadPlugins" if old_layout else "rescanPlugins")
        run("omarchy-restart-hyprctl")

    def restore_shell(self, journal, saved):
        if not self.shell.is_file():
            return
        if not journal.shell.exists():
            defaults = Path(os.environ["OMARCHY_PATH"]) / "config/omarchy/shell.json"
            saved = read_json(defaults)
        current = read_json(self.shell)
        original_layout = saved.get("bar", {}).get("layout", {})
        layout = current.get("bar", {}).get("layout", {})
        for key in ("left", "centerBegin", "center", "centerEnd", "right", "tray"):
            if key not in original_layout and layout.get(key) == []:
                del layout[key]
        # Omarchy normalizes optional empty lists when toggling the lock.
        for key in ("plugins", "disabledPlugins", "cloneSourceRestores"):
            if not current.get(key) and not saved.get(key):
                if key in saved:
                    current[key] = saved[key]
                else:
                    current.pop(key, None)
        if current == saved:
            if journal.shell.exists():
                copy_file(journal.shell, self.shell.resolve())
            elif not self.shell.is_symlink():
                self.shell.unlink()
