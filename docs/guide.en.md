# Omarchy XP user guide

[Home](../README.en.md) · [中文手册](guide.md) · [Video demo](media/demo.mp4) · [Changelog](../CHANGELOG.md)

| Task | Jump to |
| --- | --- |
| Set up or remove XP | [Requirements](#requirements) · [Install options](#install-options) · [Diagnostics and recovery](#diagnostics-and-recovery) |
| Personalize your desktop | [Start and taskbar](#start-and-taskbar) · [Theme settings](#theme-settings) · [Windows and gestures](#windows-and-gestures) |
| Manage files and devices | [Files and archives](#files-and-archives) · [Encryption and Privacy](#encryption-and-privacy) · [Resource monitor](#resource-monitor) · [Networks and devices](#networks-and-devices) · [Packages and ClamAV](#packages-and-clamav) |

## Requirements

Use an unlocked Omarchy 4.x session with Omarchy Shell. The [desktop preview](media/preview-en.png) shows the two-column Start menu and the photo browser in an isolated Omarchy 4.6.3 session running Hyprland 0.57.2. The installer checks local dependencies and suggests a pacman command for missing packages.

- **Build tools** include GCC with C++23 support, pkg-config, CMake 3.21 or later, Make or Ninja, Hyprland development files matching your running compositor, libei (`libeis-1.0`) and GLib (`gio-unix-2.0`).
- **My Computer** uses Qt 6.8 or later with Widgets, Concurrent, D-Bus, Network, Multimedia Widgets and PDF Widgets, plus llhttp, libtsm 4.1 or later and OpenSSL 3 or later. Archive codecs build from bundled sources.
- **Live previews** use Qt Quick, Wayland client libraries, wayland-scanner and wayland-protocols. The native module also links libxcb for the embedded Logitech page. The Arch packages include `qt6-declarative`, `wayland`, `wayland-protocols` and `libxcb`. A window that cannot supply an image shows its app icon.
- **Desktop tools** include Python 3.11 or later, GNU coreutils, util-linux for `lsblk`, wl-clipboard and Pillow. WebP uses qt6-imageformats, video thumbnails use ffmpegthumbnailer and media playback uses a Qt Multimedia backend.
- **Chinese input** uses Omarchy's Fcitx5 and Python GObject bindings. The installer uses sudo and Pacman to add any missing packages among `fcitx5-rime`, `rime-luna-pinyin` and `python-yaml`. Install these in advance for offline use. Removal checks package ownership, changes and dependencies.

## Install options

The download script needs curl and Python 3.11 or later. To use a published release, expand **Install a published build from GitHub Releases** under [Install](../README.en.md#install). To inspect the installer before running it or select specific options, download the script in a terminal as your regular user.

```bash
curl -fsSLo install.sh https://raw.githubusercontent.com/alextjy/Omarchy-XP/main/install.sh
```

Review the file, then run it from that directory. This example selects an older release and skips the boot image rebuild.

```bash
bash install.sh --version 1.6.0-rc.2 --desktop-only
```

| Option | Effect |
| --- | --- |
| `--version 1.6.0-rc.2` | Select a release by version, omitting the leading v. By default the installer selects the latest stable release, or the highest published RC until the first stable release. |
| `--desktop-only` | Defer cleanup of a previous XP boot screen. The old image uses the native interface once Omarchy publishes the new colors. |
| `--non-interactive` | Run sudo without prompting for input packages or legacy boot cleanup. The command fails if authorization is required and unavailable. |

The installer verifies the downloaded archive against SHA-256 checksums. Fresh installations deploy desktop components only. After sign-in, XP opens directly to the desktop. Omarchy handles disk unlock, login, system messages and screen locking.

If the installation journal lists an older XP boot screen, an upgrade backs up and removes the managed hooks and assets, preserves local edits and runs `omarchy-update-boot-splash` with sudo to rebuild the boot image.

### Offline installation

1. Prepare the [dependencies](#requirements) and a local checkout. Alternatively, download `omarchy-xp-1.6.0-rc.2.tar.gz` and `SHA256SUMS` from the same [GitHub release](https://github.com/alextjy/Omarchy-XP/releases).
2. For a release archive, place both files in one directory. Run `sha256sum -c SHA256SUMS --ignore-missing` there and check for an OK result for that archive before extracting it. If verification fails, download both files again.
3. From the extracted source directory or checkout, run `./luna install`. Use the same command to rebuild after upgrading Hyprland.
4. Press Super to open Start. Run `omarchy-xp doctor` to check your installation.

## Diagnostics and recovery

Open **Omarchy XP Theme Settings → About and diagnostics** to see the version and read-only checks. Choose **Refresh** to run the checks again or **Copy results** to copy the report. The same checks are available in a terminal.

| Command | When to use it |
| --- | --- |
| `omarchy-xp doctor` | Check the installed components and session. |
| `omarchy-xp doctor --json` | Read the results from a script. |
| `omarchy-xp update --check` | Print the available upgrade or the installed version when up to date. If another check or installation holds the update lock, retry when it finishes. |
| `omarchy-xp update` | Install a newer release if available. Otherwise print the current version. Stable installations stay on the stable channel. |
| `omarchy-xp update --version 1.6.0-rc.2` | Choose a specific release, including a reinstall or downgrade. |
| `omarchy-xp rollback` | Return to the previous version when available. |
| `omarchy-xp uninstall` | Remove XP and restore the settings it managed. |

If diagnostics report a legacy XP boot screen or interrupted boot changes, run `./luna install` from the source directory. Rolling back to a release that had a managed XP boot screen restores its saved files and rebuilds the boot image.

Rollback checks the previous version’s file list and backups before making changes. If an older rebuild left an incomplete record or a backup is damaged, run `omarchy-xp doctor` to check the installation journal and the first backup. Keep `~/.local/state/omarchy/luna-install/` and restore any missing originals from a trusted backup before retrying.

If the command is missing, reopen the terminal and check that `~/.local/bin` is on `PATH`. For an older installation, run the installer from the source directory. If window borders or previews stop working after a Hyprland upgrade, match the development files to the running version and rebuild.
If the command is missing, reopen the terminal and check that `~/.local/bin` is on `PATH`. For an older installation, run the installer from the source directory. XP checks the window plugin after Omarchy updates, on login and when you switch back to XP. It rebuilds the plugin as needed. If an update replaced the running Hyprland executable or its libraries, sign out and back in, then run `omarchy-xp doctor`.

The installer keeps the original backup in `~/.local/state/omarchy/luna-install/` across upgrades. A failed upgrade restores the previous installation. After an interruption, rerun the install command to recover. If you installed 1.2.0 manually and an older installer recorded XP as your original theme, pass the actual previous theme directory name on the first upgrade, for example `./luna install --adopt-legacy vantablack`.

To uninstall from settings, press Ctrl+F, search for **uninstall** and confirm in the dialog. You can also run `./luna uninstall` from the source directory. With XP active, removal restores the original theme and wallpaper. If you switched away, your chosen theme stays active. Edited files stay in place, with conflicting originals saved under `~/.local/state/omarchy/luna-originals-*`. Desktop files, avatars and shortcuts are yours to keep. The installer checks optional packages for changes and other dependents before removing them.

## Start and taskbar

- Press either Super key or click Start. Type an app name, use the arrow keys to select a result and press Enter. Esc clears the query, then closes the menu. Tab and Shift+Tab cycle between menu sections. Use Page Up and Page Down for long lists.
- Click the portrait to choose a built-in avatar or browse for an image. The lock screen shares this portrait. Enter submits your password, Esc or Ctrl+U clears it. Switching themes restores Omarchy's lock screen.
- Hover over a workspace number to preview its windows, including minimized ones. Click the number to switch. Drag a task button horizontally to move its whole workspace group and reassign the occupied workspace numbers.
- Launch an app from the desktop or Start to see its window expand from the icon. When the launch position is unknown, the window appears immediately. Opening takes 245 ms and closing takes 185 ms.
- Click an active task to minimize it and click again to restore. The window and frame scale together toward the task button in 195 ms and return in 255 ms. Start slides from the bottom edge and the shelf slides from the top. Panels slide in over 165 ms and out over 125 ms. Reduced motion switches directly to the final state. Right-click a task or title bar for window commands. Hovering leaves keyboard focus where it is.
- Click the arrow by the clock to expand the tray. Right-click to pin or hide icons. Hover over a notification to expand it.
- Right-click the desktop to create shortcuts. Toggle apps with Space and confirm the selection. Drag local files onto the desktop to copy them into `~/Desktop`. Press F2 to rename, Alt+Enter for properties or Shift+F10 for the context menu. Press F5 or choose **Refresh** to reload the desktop. Icons briefly dim unless reduced motion is enabled. Right-click a file or folder for **Encryption and Privacy**.

## Desktop widgets

Right-click the desktop and select **Desktop widgets → Add a widget**. Choose an analog or digital clock, calendar, weather, system monitor, sticky note, music player or countdown. Each copy keeps its own options. The calendar shows lunar dates and common festivals. Weather queries [Open-Meteo](https://open-meteo.com/) after you enter a city and caches results for 30 minutes. The monitor shares taskbar samples. The music player uses MPRIS. Notes save automatically. Countdown notifications due during a lock appear after unlock.

Right-click a widget to resize, duplicate, lock or remove it. **Edit widget layout** enables dragging and a resize handle. Use Tab, the arrow keys and Shift with the arrow keys to position and resize widgets. Enter opens settings and Esc finishes editing. **Theme settings → Desktop widgets** manages displays, snapping, icon avoidance, battery saving, online data, opacity, appearance, packages and instances. Removing a note also removes its contents.

Choose **Install Agent skill** to install [luna-make-widget](../alextjy.luna/widgets/luna-make-widget/SKILL.md) under `~/.agents/skills/`. Once your agent discovers the skill, ask it to create, preview and place a widget. The same panel updates and removes the skill. A locally edited skill is preserved.

### Build a custom widget

Under **Custom widgets**, enter the absolute path of a new folder with a lowercase name such as `desk-card`. Select **Custom QML → Create example** to generate a greeting and date card. Existing folders are preserved. To start from a built-in instead, choose its template. For example, the system monitor exposes its rows in `manifest.json` under `items`.

1. Open the source folder in an editor. `manifest.json` defines the ID, sizes and default options. Change `pixels: 22` to `pixels: 18` in `Widget.qml` and edit `greeting` in `i18n/en.json`. Keep the same keys in `zh-CN.json` and `zh-TW.json`. Keep the root item's `required property var api` and the `Luna/` controls.
2. Select **Validate and preview** to render a PNG with offline sample data. Fix any errors in the source and try again. Verification, previews and installation require `bubblewrap` and `qt6-declarative`.
3. Choose **Install → Add a widget**. Set **Label** on the placed copy to personalize its greeting. After editing the source, reinstall the same ID to update all copies while keeping their labels and positions. **Reload** reads the installed revision.

Use `omarchy-xp widget` after installation or `./luna widget` in a checkout. In this example `local.desk-card` identifies the package and `welcome` identifies one copy on the desktop.

```bash
omarchy-xp widget create desk-card --template custom
omarchy-xp widget validate desk-card
omarchy-xp widget preview desk-card --language en --style glass --output desk-card.png
omarchy-xp widget install desk-card
omarchy-xp widget place local.desk-card --key welcome --screen primary --anchor top-right
omarchy-xp widget set welcome '{"options":{"label":"Studio"}}'
omarchy-xp widget list
```

Use `omarchy-xp widget rollback local.desk-card` to restore the previous revision. Reinstalling a damaged widget preserves that revision and local edits. `omarchy-xp widget uninstall local.desk-card` removes the package and all its instances while keeping your source folder.

Custom QML defaults to periodically refreshed sandboxed images. For live interactions, review the QML, imports and helpers before enabling desktop privileges after preview or using `install DIR --trust`. Trusted code runs with the desktop shell’s privileges. Python providers run in an offline sandbox. The host handles online feeds. Switching themes stops the host. Uninstalling XP removes the managed, unmodified skill and keeps the layout and notes in `~/.config/omarchy/luna-widgets.json` and packages in `~/.local/share/omarchy-xp/widgets/`.

Start XP MCP with `omarchy-xp mcp --allow files --allow desktop`. Inspect `widget.create` and related actions with `list_capabilities`. Each line below is one `run_action` input. Use the same arguments with `omarchy-xp run` and supply absolute paths. Creation, validation and previews require `files`. Managing packages, instances and layout also requires `desktop`. Development works offline. A detected desktop session must be unlocked.

```jsonl
{"action":"widget.create","arguments":{"directory":"/home/me/desk-card","template":"custom"}}
{"action":"widget.validate","arguments":{"target":"/home/me/desk-card"}}
{"action":"widget.preview","arguments":{"target":"/home/me/desk-card","language":"en"}}
{"action":"widget.install","arguments":{"directory":"/home/me/desk-card"}}
{"action":"widget.place","arguments":{"id":"local.desk-card","key":"welcome"}}
{"action":"widget.set","arguments":{"key":"welcome","changes":{"options":{"label":"Studio"}}}}
```

Previews return `image` as a PNG data URL and the declared `feeds`. For a source folder, pass the returned `digest` as `expected` when installing to check for changes since preview. Installing with `allowFeeds: true` requires `network`. Installing with `trust: true` requires `network`, `lifecycle` and `confirm: true`. Inspect instances with `widget.list`. Reading live instance data with `widget.frame` or `widget.data` also requires `network`. Managing `widget.skill` requires the additional `agent` scope. Pass `id` and `confirm: true` to `widget.uninstall`.

### Combine local and online data

Ask the agent to show a GitHub repository’s stars, local CPU usage and a build queue on one card, preview it with samples and place it in the top right. Widgets can subscribe to system resources, GPU, network traffic, battery, media and available updates. Other apps can export selected fields to a regular JSON file such as `~/.local/share/omarchy-xp/widget-data/queue.json`.

Review the URLs and select **Allow this package’s HTTPS feeds** when installing, or use `omarchy-xp widget install DIR --allow-feeds`. The host fetches JSON directly from up to four fixed public HTTPS URLs and reads up to four named local files, each limited to 64 KiB. The sandboxed view can combine the results. Previews run offline and accept `preview DIR --samples samples.json`. See the [Agent skill](../alextjy.luna/widgets/luna-make-widget/SKILL.md#combine-local-and-online-data) for the manifest and Python examples.

Select an instance under **On the desktop** to inspect its sources and toggle local and online data separately. Turning off online access for one widget also hides its cache. Turning off online updates globally keeps the last cached readings available. The global local data switch pauses widget subscriptions and file reads. These switches control host-provided data. Trusted in-process QML has desktop privileges.

## Theme settings

![English theme settings with desktop options](media/settings-en.png)

Right-click the desktop and open **Omarchy XP Theme Settings**. Search with Ctrl+F, select a result with the arrow keys and press Enter. Ctrl+Tab and Ctrl+Shift+Tab move between pages. Most changes take effect immediately. A star marks an unsaved rule. Press Ctrl+S to save the current rule, or use Apply in Logitech quick settings.

Switch windows or workspaces and use the taskbar or Start to return to the same page. The resource monitor, shelf, selection toolbar and widgets open their settings in that window. Click **Close**, use the title bar’s × button or press Alt+F4 to close it. Choose **Cancel** to keep editing unsaved drafts.

- **Language**. Search for “language” and choose **Change language…** to change the entire Omarchy session. Luna supports English, Chinese (Simplified and Traditional), Hindi, Spanish, Arabic, French, Bengali, Portuguese, Indonesian and Urdu. Spanish locales share the Mexican Spanish translation. Brazilian Portuguese has a dedicated translation and other Portuguese locales use European Portuguese. Omarchy determines which regions appear in the picker. Missing strings fall back to English. Reopen My Computer and its tools to refresh translations. Folder names follow the filesystem.
- **Wallpaper**. Select a thumbnail on the desktop page or press Super+Ctrl+W for Omarchy's picker. Toggle **Animate the wallpaper** to control motion. On battery, the default switches to a still image at 30% or below. Adjust the threshold or select a fixed battery mode. Locking the screen or covering the workspace with tiled, maximized or full-screen windows pauses rendering.
- **Icons**. Set rows, columns, size and sort order. Grid snapping allows gaps. Auto-arrange fills them. Shift-click a range or Ctrl-click individual icons, then drag the group. Esc cancels the drag.
- **Sound and appearance**. Preview desktop event sounds in settings. Volume follows the system. Switching themes restores the previous cursor and icon settings. See the [terminal palette](../alextjy.luna/terminal/preview.png) and [cursor set](../alextjy.luna/Omarchy-XP/preview.png).
- **Input**. In **Touch and input**, enable automatic switching to associate input sources with applications. Super+I cycles sources. Click the taskbar language button to move forward or right-click to go back. Fcitx5 users can also use the [Smart ABC skin](media/abc-en.png).

### Edge shelf

Rest the pointer on the top edge for 350 ms or drag a file or text there to open the shelf immediately. The corners stay available for hot corners. In **Omarchy XP Theme Settings → Edge shelf**, choose an edge, set the delay and select or reorder the panels. Side edges and narrow screens use tabs. Drag over a tab to choose a destination.

Choose **Keep open** while working across apps. After editing, press **Esc** or click the close button to put the shelf away. Run `omarchy-shell alextjy.luna shelf` to toggle it on the current screen.

The default storage folder is `~/Documents/Luna Shelf`. Type a path, browse or drop a folder into the path field, then choose **Apply**. Changing folders loads the new location. Existing files stay where you saved them, including when you switch themes or uninstall.

| Panel | How to use it | Storage |
| --- | --- | --- |
| Notebooks | Click **+** to start a notebook or the magnifying glass to find one by title. Dropped text goes at the end. | Each notebook has a Markdown file in `Notes/`. Its name starts with the title and ends with an ID to distinguish duplicate titles. |
| To-do lists | Press Enter to add another task. Drop multiple lines to add several tasks at once. | Each list has a Markdown file in `Tasks/` with `- [ ]` and `- [x]` checkboxes. |
| Clipboard | The likely source app appears below text and images. Click to copy. Star an entry to save it. Use the star in the header to show saved clips. | `Clipboard/` holds saved clips and dropped text. History comes from Omarchy, with the current clipboard text available when the history service is off. |
| Temporary files | Drop local files or folders to keep copies. Drag them into apps or open the folder from the header. | `Files/` keeps copies until you remove them. Duplicate names get a number. Dropped text becomes a text file. |

**Likely from** uses the window at copy time and the matching Omarchy history entry. Older clips, apps excluded in the selection toolbar and unmatched copies show **Unknown source**. The shelf keeps sources in memory until you lock the screen, restart the shell, disable the Clipboard panel or remove the history entry. Saved clips contain only the original content.

Notebooks and lists save as you type. Closing the shelf or switching documents submits pending edits immediately. If a file changed in another app, the shelf saves your edits in a separate file. If saving fails, fix the folder and click **Retry** while the shell is running.

### Selection toolbar

Drag over text or double-click a word in an app that publishes the Wayland primary selection (PRIMARY). The toolbar opens near the pointer on release. The app keeps keyboard focus. Press Esc, scroll, type, move the pointer away or click elsewhere to dismiss the toolbar. Selecting text leaves your regular clipboard available for paste.

- **Edit and paste**. Detected editable fields offer Cut and, when the clipboard contains text, Paste. Hold the left mouse button for half a second and release in a field to show Paste on its own. Terminals use Ctrl+Shift+V. The input source indicator takes priority if configured for a long click.
- **Keyboard controls**. Select text and press **Super+Alt+V**. Navigate with Tab, Shift+Tab or the left and right arrows, then press Enter or Space. You can also bind `omarchy-shell alextjy.luna popclip` to a shortcut.
- **Context actions**. Open a URL, compose email or show a local path's folder in My Computer. Enable extra buttons to copy in uppercase, lowercase or as a single line.
- **Web actions**. Choosing Search, Translate or a custom action sends the selection to that site in your browser. Pick a search engine in settings. Google Translate uses your Omarchy language. For a custom action enter an HTTPS address such as `https://en.wikipedia.org/wiki/Special:Search?search={text}` and choose **Apply**.

Choose the settings icon at the end of the toolbar or search for `PopClip` in Theme Settings. Reorder actions, switch to manual activation or exclude apps by ID (the `class` field in `hyprctl -j activewindow`). Luna skips known password fields, sensitive selections and non-text data. Text is limited to 64 KiB and web queries to 2048 UTF-16 code units. Selection and edit detection depend on the app's Wayland and accessibility support.

#### Develop a local selection action

Select three lines containing `A`, `B` and `A`, then run [unique-lines](../alextjy.luna/examples/selection/unique-lines) to copy the first two lines. [word-count](../alextjy.luna/examples/selection/word-count) counts whitespace-separated words. Review the script first. It runs with your account's permissions. From the repository root or an installed copy at `~/.config/omarchy/themes/omarchy-xp`, copy the example into your actions directory.

```sh
actions="${XDG_CONFIG_HOME:-$HOME/.config}/omarchy/luna-actions"
mkdir -p -m 700 "$actions"
install -m 700 alextjy.luna/examples/selection/unique-lines "$actions/unique-lines"
```

1. Open **Theme Settings → Selection toolbar → Local actions**. Enter `unique-lines` and click **Apply**. Register up to eight filenames, separated by commas. Use 1–32 ASCII letters or digits, with hyphens and underscores allowed after the first character. Use a real directory and regular executable files owned by your account. Group and other users must have write access disabled.
2. Check **L1 · unique-lines** under **Toolbar actions** and move it into place. Labels `L1` through `L8` follow registration order. Each click or keyboard confirmation runs the program once. Uncheck it to disable it. Removing its name and applying the change removes the button. You manage the script file yourself.
3. In your own program, read standard input until EOF. The selection arrives as UTF-8 with the original whitespace and line breaks. Write the result to standard output and exit with status 0 within three seconds. Input and output must each contain 1 byte to 64 KiB of UTF-8 text free of NUL characters. Luna preserves the clipboard on timeout, error or stale results. Treat the selection as data in your script.

Inspect `./luna config get selection` first. Register filenames in `selection.local` and set the enabled buttons in order in `selection.items`. Each array replaces its previous contents. This minimal example keeps Copy and the local filter. For MCP, pass the same changes to `apply_config`. Configuration requires the `rules` scope.

```sh
./luna config apply '{"selection":{"local":["unique-lines"],"items":["copy","local:unique-lines"]}}'
./luna selection show
./luna selection list
./luna selection invoke '{"id":"local:unique-lines","revision":"REPLACE_WITH_LIST_REVISION","confirm":true}'
```

Keep the source window focused in an unlocked XP session, for example by calling from a remote terminal. If the toolbar is already visible, start with `list`. Substitute the returned `revision` in the invocation or pass it to `selection.dismiss` to close the toolbar. MCP uses `run_action` with arguments such as `{"action":"selection.invoke","arguments":{"id":"local:unique-lines","revision":"REPLACE_WITH_LIST_REVISION","confirm":true}}`. Show, list and dismiss require `desktop` and `rules`. Invocation also requires `files`, plus `transfer` for links, email and web actions. A successful local action returns `{"copied":true}`. List again if the selection changed. Check the clipboard after a timeout before retrying.

### Theme releases

Under **Updates and cables**, select **Check now**. When a newer release appears, choose **Install update**. The installer checks that the offer is still current. Updates restart Omarchy Shell and preserve the installed desktop or full scope. Stable installations stay on the stable channel.

Scheduled checks and automatic installation are off by default. Set the interval between 15 minutes and 7 days to check GitHub Releases while XP is active and unlocked. You can opt into automatic installation separately. If the update requires a password, start it manually. The software package check below has its own schedule.

### Omarchy XP for Android

Install Omarchy XP (`io.github.alextjy.omarchyxp`) on Android 12 or newer for Nearby lock, the shelf and Remote desktop. Only Nearby lock needs Bluetooth permission.

**Moving from 1.7 or earlier**

Android installs 1.8 alongside the previous app because the package name changed. In the old shelf, tap ⋮ beside each item and choose **Export**. Open the matching section in the new shelf and tap **Import**. If you use Nearby lock, stop the old connection, remove the old binding on the computer and pair again with the new app. Compare the fingerprints. Check your data and pairing before removing the old app. Updated desktop ADB commands connect to the new shelf.

Set `ANDROID_HOME` to an Android SDK with Platform 35 and Build Tools 35.0.0. With JDK 17 or later and `zip` installed, run `bash android/build.sh` from the repository root. Install `android/build/omarchyxp.apk` on the phone. Keep `android/build/debug.p12` on the build machine to sign future updates.

### Android phone remote

1. Connect both devices to Tailscale. Allow the phone to reach TCP port 47931 on the computer over Tailscale. The computer needs an unlocked XP desktop and the Tailscale CLI. Both the `tailscale0` interface and userspace networking use the computer's Tailscale IPv4 address. Let Omarchy XP use the Tailscale VPN on Android.
2. Choose **Theme settings → Android phone → Allow remote control**. On the phone, open **Omarchy XP → Remote desktop**. Enter the displayed Tailscale IPv4 address and eight-digit code within two minutes and tap **Connect**. Start again on the computer after five failures or a timeout.
3. Tap a window in **Windows** to switch workspaces or restore a minimized window. The number on the right identifies its workspace. **Apps** lists application shortcuts on the XP desktop. Tap to launch one. Adding or removing a shortcut updates the drawer.
4. **Desktop** starts sharing the focused monitor. Tap to click, hold to right-click, drag with one finger and scroll with two. Choose **Keyboard** to send text, Enter, Backspace, Tab or Esc. The computer needs Wayland screen capture and virtual pointer access, plus `wtype` for keyboard input.

Moving the app to the background pauses the connection. Return to the same page within five minutes to resume or tap **Reconnect** after a network interruption. **Disconnect** on the phone, **End remote control** on the computer and locking the computer all revoke access. The phone remembers the last computer address and holds the session credential in memory. Enable clipboard sync separately in the shelf.

Run `omarchy-xp remote list` in an unlocked XP session or call MCP `run_action` with `{"action":"remote.list","arguments":{}}`. Listing, focusing and launching require `desktop` and `files`. All other remote operations additionally require `devices`, `network`, `security` and `transfer`.

| Operation | Arguments and result |
| --- | --- |
| `remote.list`, `remote.focus`, `remote.launch` | Read `windows` and `apps`. Pass the current window or application `id` to focus or launch. Refresh if the target closed or its shortcut was removed. |
| `remote.start`, `remote.status`, `remote.stop` | With explicit consent, run `omarchy-xp remote start '{"confirm":true}'`. Pairing returns `address` and `code`. Read the connection state, peer and viewing status with `status`. Use `stop` to revoke access. |
| `remote.view` | While the phone is connected, set `enabled` to start or stop sharing. Read the new `frame` identifier after a monitor change or a restart. |
| `remote.pointer`, `remote.type` | Supply the current `frame` once the screen is ready. For pointer events use integer `x` and `y` from 0 to 10000 relative to the top left, and `kind` of `tap`, `right`, `press`, `move`, `release`, `up` or `down`. For keyboard input supply either `text` (up to 512 UTF-16 units) or `key` (`Return`, `BackSpace`, `Escape` or `Tab`). |

### Android shelf

Open **Luna Shelf** on the home screen. Pairing is optional. The app keeps its own private files, so export anything you want to keep before uninstalling.

- Choose **New** in Notes or Tasks, enter a title and content and tap **Save**. Add tasks individually, check them off or choose **Edit Markdown**. If another editor changed the entry, save a copy.
- Share text or a single file from another app and choose a section. To keep a clip, choose **Clipboard → New** and paste. The list contains only entries you save. Use ⋮ for copying, favorites, sharing, export and deletion. Removing a favorite returns it to Clipboard.
- Choose a section and use **Import**. Files keeps a copy and numbers duplicate names. Text entries use UTF-8 up to 2 MiB. To exchange entries with the desktop, put Markdown in `Notes/` or `Tasks/` with a `# Title` heading and `- [ ]` or `- [x]` for tasks. Store favorites in `Clipboard/*.txt` and file copies in `Files/`. Copying text to the system clipboard supports up to 128 KiB.

**Sync the clipboard over Tailscale**

1. Connect both devices to Tailscale and allow the phone to reach TCP port 47652 on the computer over Tailscale. Enable the desktop shelf’s Clipboard panel and Omarchy clipboard history. Keep both devices unlocked.
2. Click ⇄ in the desktop Clipboard panel. On the phone, open the shelf’s Clipboard tab and turn on sync over Tailscale. Enter the computer’s Tailscale IPv4 address and eight-digit code within two minutes and tap **Connect**.
3. Both devices now send newly copied plain text up to 128 KiB, skipping clips marked sensitive. Incoming text replaces the current clipboard and follows Omarchy history settings on the computer. Leaving the phone shelf, locking either device, disconnecting or stopping sync ends the session. Pair again to resume.

Run `omarchy-xp phoneShelf syncClipboard '{"enabled":true}'` to obtain `pairing.address` and `pairing.code`. Read `phase` with `omarchy-xp phoneShelf clipboardStatus` (`off`, `starting`, `pairing`, `connected`, or `failed`). Pass `{"enabled":false}` to stop or cancel pairing. In MCP, grant `desktop`, `network`, `devices`, `files` and `transfer` and use `run_action` with `phoneShelf.syncClipboard` or `phoneShelf.clipboardStatus`.

**Manage phone shelf entries over ADB**

Authorize the computer for `adb`, select the device with `ANDROID_SERIAL` if needed, unlock the phone and keep the shelf in the foreground. Run `omarchy-xp phoneShelf list '{"kind":"notes"}'` or start `omarchy-xp mcp --allow devices --allow files --allow transfer` and call `run_action` with `{"action":"phoneShelf.list","arguments":{"kind":"notes"}}`. An active desktop must also be unlocked.

| Operation | Arguments and result |
| --- | --- |
| `phoneShelf.list` | Pass `kind` as `notes`, `tasks`, `files`, `clipboard` or `favorites`. Optional `search` filters titles, filenames or clip text. Use the returned `kind`, `name` and `version` to identify an existing item. |
| `phoneShelf.read`, `phoneShelf.save` | Read or save a text entry. Supply `kind` and `body` to create an entry, plus `title` for notes or tasks. Include both `name` and `version` to edit. |
| `phoneShelf.import`, `phoneShelf.export` | Import from an absolute computer `path` into `kind`. Export an existing item to an unused absolute computer `path`. |
| `phoneShelf.favorite`, `phoneShelf.copy`, `phoneShelf.share`, `phoneShelf.delete` | Identify the existing entry. Set `enabled` to move a clip between Clipboard and Favorites. Copy writes to the phone clipboard. Share opens the Android chooser. Delete requires explicit confirmation and `confirm: true`. |

### Android lock

Use an Android 12 or newer phone and a computer with BlueZ and a Bluetooth adapter that supports BLE peripheral advertising. `./luna install` builds the desktop component with the welcome screen.

1. Pair the computer and phone in system Bluetooth settings and check the pairing code. Open **Omarchy XP Theme Settings → Android phone → Pair phone**. Within two minutes, open **Omarchy XP → Nearby lock** on the phone, allow nearby devices, select the computer and tap **Start connection**. Stop the foreground service from the notification or the app.
2. Compare all four groups of the public key fingerprint. If they match, select **Fingerprints match** on the computer. New laptop pairings default to locking on lid close and unlocking on opening. Other computers default to **Off**. Change the mode here for existing pairings. If readings do not arrive, check Bluetooth, the selected computer and pairing prompts. The BLE connection needs authenticated encryption and an ATT MTU of at least 167 bytes.
3. Sit at your desk with the phone in its usual place. Once the signal settles, choose **Use current seat**. Choose **−3 dB** to accept a weaker signal or **+3 dB** to require a stronger signal.
4. In lid mode, closing the lid immediately requests a lock even when the phone is offline. Opening the lid, including waking from lid sleep, starts a 30-second check. Three new strong readings from your paired phone over at least three seconds unlock the desktop automatically. The phone screen can stay off and you can leave the mouse still. Use your password or fingerprint after a timeout, manual lock, unrelated sleep or any password entry. Boot login and disk encryption use the system prompts.

Run `omarchy-xp nearby` commands in an unlocked XP session. Start MCP with `omarchy-xp mcp --allow devices --allow security`. Call `run_action` with the same arguments, for example `{"action":"nearby.status","arguments":{}}`.

- After Bluetooth pairing, run `omarchy-xp nearby pair` and check `omarchy-xp nearby status` within two minutes. Compare all four groups in `display` with the phone. Once they match, substitute the full `candidate` in `omarchy-xp nearby trust '{"fingerprint":"FULL_CANDIDATE","confirm":true}'`. Recheck if the candidate changes or the reading expires.
- `omarchy-xp nearby mode '{"mode":"lock","confirm":true}'` selects lock only. Choose `off` to disable, `lid` for lid events, `touch` to require input on return or `auto` for automatic return.
- In off mode, use `preview` for two minutes of readings. Run `calibrate` with a stable signal, `adjust '{"delta":3}'` for a ±3 dB step or `threshold '{"near":-61}'` for an integer from −85 to −35 dBm. Read both `near` and `far` in `status`.
- Use `cancel` to end pairing or timed preview and `forget '{"confirm":true}'` to revoke trust. Theme snapshots exclude phone authorization.

The phone connects directly at startup. After a 12-second timeout it retries, alternating between a background wait of up to 45 seconds and a direct connection. If the lock service is unavailable, reopen pairing or check the selected lock mode. Waiting for a verification request means the Bluetooth subscription succeeded.

If subscription stalls, check both devices for pairing prompts. Pairing saves the phone fingerprint. Live readings indicate an active connection. If Bluetooth authentication fails (ATT 0x05), keep Bluetooth and the phone service running for automatic retries. If repeated attempts never produce readings, stop the connection, forget the previous Bluetooth pairing on both devices, then pair again and compare the numbers. Reopen the pairing window on the computer and start the phone connection.

To test, choose **Lock only** and wait for departure detection to arm. Turn off Bluetooth on the phone and leave the computer idle until it locks. Turn Bluetooth back on to let the running service reconnect. Unlock with your password or fingerprint, check that readings resume and then test input and automatic return separately. Each new subscription needs fresh readings. A manual lock still requires normal authentication. Uninstalling removes the phone key and local shelf data. After reinstalling, compare fingerprints and bind again.

The phone samples roughly every two seconds. In walk-away modes, three consecutive strong readings over at least three seconds enable departure detection. A weak median signal for eight seconds or twenty seconds without a valid reading triggers a lock once the desktop has been idle for five seconds. Stopping the phone service counts as signal loss. Returning requires three strong readings again. In input mode a new signed reading must arrive within five seconds of your gesture.

Android Keystore holds the private key. The desktop saves the SHA-256 public key fingerprint, mode and threshold. Your body, furniture and antenna position affect the signal. Leaving your phone nearby or a Bluetooth relay could let someone else open the session. **Lock only** keeps password or fingerprint authentication for every unlock.

Switching away from XP pauses detection. Switching back restores your preferences. Uninstalling XP removes the desktop service and preserves theme preferences. To revoke access, select **Forget phone** before uninstalling, then stop the phone service. Manage Bluetooth pairing and the phone app in system settings. Pair again after reinstalling the app or changing phones.

### Calendar subscriptions

Click the clock to see lunar dates for 1900–2100, including leap months. Switch them off under **Calendar**. Search by name or region code to subscribe to Google holiday calendars for multiple countries and regions. The picker lists 250 regions. The panel identifies empty calendars from the provider.

Add one public `https://` or `webcal://` iCalendar feed from Apple Calendar, Google Calendar or another provider. Luna reads all-day events, multi-day events and common yearly recurrence rules. One rule can specify several months, days or weekdays, such as the first Monday in May and September. The calendar includes extra dates and skips excluded or cancelled occurrences.

Hover over or tap a marked date for details. Opening the calendar refreshes stale feeds once a day. A failed refresh keeps cached events and allows another attempt after 15 minutes. Removing a custom subscription deletes its cache and its private URL file at `~/.config/omarchy/luna-calendar.url`.

### Omarchy settings and plugins

Change workspace layout, gaps, corners, transparency, animations, night light, text size, icons, bar, clock, dock, notifications, power and default apps. The available settings depend on the installed Omarchy commands and hardware. Open native menus from this page for fonts, keyboard, region, network and security. These changes apply to your Omarchy session.

Under **Omarchy plugins**, search by name, inspect sources and install from a Git HTTPS address. Enable, disable, update or remove a plugin after reviewing the prompt. Luna protects built-in components and its own plugins and checks local changes and repository ownership before updates and removal. Reloading plugins may close Settings.

### Fonts

K1 uses a 15 px base size. Inter, JetBrains Mono and Noto Serif ship with the component library. Chinese uses the regional Noto Sans CJK and Noto Serif CJK families. The system supplies other scripts, Liberation, Carlito, Caladea, emoji, symbols and math fonts. [Font preferences](../k1/fonts/families.json) · [Component library](../k1/README.md)
### Smart ABC

Fcitx5 ClassicUI displays candidates in a vertical list. A blue highlight marks the current candidate. Use the arrows at the bottom right to change pages. The candidate list and menus use K1 fonts, colors and spacing. Leaving XP restores the previous appearance and keeps your manual edits.

XP includes [cloudwu's Smart ABC · Mod](https://github.com/cloudwu/abcm) as its default Chinese input method. It adds Rime to the current Fcitx5 group and places `luna_abcm` first in the Rime menu. The direct keyboard and other input sources stay available. A default engine for another language, such as Japanese, keeps its priority. Use Super+I or the taskbar language button to select Rime.

- Type `nihao` and press Space to see candidates. Press Space again for 你好 or choose by number. Use `-` and `=` to change pages.
- Append stroke digits 1–8 to narrow a match, as in `ni32`, or type `u32` to search by strokes alone. Type `zhongguo` followed by `[` or `]` and Space to enter 中 or 国.
- Type `i123` and press Space to enter 一二三. Type `vhello world` and press Enter to insert the English text.

Open **Theme Settings → Touch and input → Smart ABC · Mod** to adjust character forms, punctuation, candidate pages, stroke hints, learning, completion, English keywords and mode keys. **Settings section** opens each Rime section as JSON, including spelling, recognition, key bindings, punctuation maps, the dictionary and engine components. The schema ID and prism use the reserved name `luna_abcm`.

Click **Apply** or press Ctrl+S to save and deploy. Omarchy restarts its running Fcitx5 service to load the changes. **Undo changes** discards edits. **Restore Smart ABC defaults** loads the original settings for review before applying. Preferences live in `~/.config/omarchy/luna-abcm.json`. Clearing the default checkbox and applying, switching away from XP or uninstalling restores the previous selection and keeps later edits and learned words. Returning to XP uses the saved preferences.
### MCP server

1. Right-click the desktop and open **Omarchy XP Theme Settings → MCP server**. Turn on **Enable local MCP access**. Access starts off and is read-only when first enabled.
2. Choose **Allow changes to Luna** or **Allow changes to Omarchy** as needed. Permissions apply to all local MCP clients running as your user.
3. Choose **Copy JSON** at the bottom of the page and merge the `omarchy-xp` entry into your client's `mcpServers` object. For a client with separate fields, choose stdio, enter `omarchy-xp` as the command and add `mcp` and `--settings` as arguments. Use the absolute path in the copied JSON if the client cannot find the launcher.

The client starts `omarchy-xp mcp --settings` on demand and communicates over standard input and output. Turning access off, locking the desktop or switching away from XP blocks new calls on existing connections. Unlocking or returning to XP restores your preferences. Reconnect the client to refresh a cached tool list.

| Tool | Usage |
| --- | --- |
| `get_theme_settings` | Inspect desktop icons, bundled wallpapers, sounds, the resource monitor, snapping, gestures and input indicators. |
| `set_theme_setting` | Change a single preference such as `windows.gap` to `8` or `resources.items` to `["cpu", "memory"]`. |
| `get_omarchy_settings` | Query installed themes, languages, fonts, icons, display, workspaces, bar, dock, default apps and power settings. Unavailable settings appear as `null`. |
| `set_omarchy_setting` | Set a single option such as `dockPosition` to `"left"`. Switching the `theme` pauses MCP access. Language changes may require desktop authentication. |

Pass a `key` to read one setting, or omit it to get the catalog with current values and choices or ranges. Writes take `key` and `value`. Include `expected` to guard against concurrent edits. For example, `{"key":"windows.gap","value":8,"expected":0}` updates the gap only if it is still zero. Successful writes return the previous and current values. The settings page controls access permissions.

## Windows and gestures

You can maximize multiple windows on the same workspace. Use the taskbar to switch between them and Restore to return just the selected window to its previous size. A regular floating window opens above maximized windows. Moving a maximized window to a workspace with another maximized window preserves both.

Hover over the Luna maximize or restore button for half a second, right-click it or touch and hold to open the snap grid. Click a position or press a number on the keypad. Esc cancels. Under **Hot corners**, assign each corner an action such as opening Start, showing the desktop or switching workspaces. Set a dwell time between 150 and 1500 ms. All four actions start disabled.

Use **Touchpad** to set tracking and scrolling speeds, natural scrolling, tap to click, two-finger right-click, disable while typing, tap dragging and drag lock. On supported hardware, select three- or four-finger dragging. Reset the page to restore the system settings.
Luna automatically adjusts vertical two-finger scrolling in lists and notifications. The same adjustment applies to standard Qt Quick views in compatible Qt 6 Wayland apps launched from the XP desktop, Start menu, or a launcher that inherits the theme environment. Quit and reopen running apps to load the plugin. Sandboxed apps and apps that bundle Qt may be unable to load it. Switching away from XP disables the adjustment on the next gesture.

Hold Super and press Tab to open Exposé. Press Tab again to advance, use Left or Right to preview another workspace and release Super to switch. Esc cancels. Page Up and Page Down move through crowded pages.

Drag a title bar until the pointer meets an edge. The shaded area shows the result. By default, the top maximizes, the sides take half a screen and corners take a quarter. Move away or press Esc to cancel. Drag a shared border to resize adjacent windows together.

Right-click the title bar and press P, then select a position using the number pad layout. For example, 7 selects the upper left and 5 centers the window. For Move and Size, use arrow keys for eight-pixel steps, hold Shift for single pixels and press Enter to confirm. On a touchscreen, long-press the title bar for the same menu.

| Two-finger gesture area | Swipe horizontally | Swipe up or down | Pinch or spread |
| --- | --- | --- | --- |
| Luna title bar | Snap left or right | Maximize or minimize | Close or toggle full screen |
| Task button | Cycle windows of the same app | Activate or minimize | Close the app's windows or launch another instance |
| Empty taskbar | Cycle workspace windows | Restore or minimize workspace windows | Pinch to restore snapped windows |

Slide back to the starting point, pause for 800 ms or press Esc to cancel. Under **Title bar gestures** and **Taskbar gestures**, hover over a gesture, focus its drop-down or tap its diagram to replay the motion.

For custom gestures, open **Touch and input → Touch actions** and add or select a rule. The preview shows you which keys to hold and how to press the main key, use the mouse or move your fingers. Choose **Replay** to watch again. Swipe labels and arrows follow the physical direction of movement, including when **Reverse swipe direction** is on. Turning off system animations leaves a still diagram. Optionally specify an app and save the rule. App-specific rules take priority. Ctrl+Z restores the last deleted rule. [Watch the rule, title bar and taskbar previews](media/gestures-en.webp)

## Headless controls and MCP

Use `./luna` from a checkout or `omarchy-xp` after installation. Both the CLI and the local stdio MCP server use the same operation registry. Discover the installed capabilities, then inspect a setting or an operation's argument schema.

```bash
omarchy-xp status
omarchy-xp capabilities
omarchy-xp capabilities files.search
omarchy-xp config list
omarchy-xp config get windows.gap
omarchy-xp config set windows.gap 8 --expected 0 --dry-run
omarchy-xp config set windows.gap 8 --expected 0
omarchy-xp config get windows.gap
```

Keep the original JSON types in `expected`. Booleans are distinct from numbers. The capability list shows extra permissions by argument under `conditionalScopes`. For example, `mole.run` requires `files` and its `uninstall` command also requires `packages`.

Replace 0 with the value you read. A stale expectation returns `conflict`. To change several options together, use `config apply '{"windows":{"gap":8},"resources.interval":2000}' --dry-run`, review the changes and repeat without `--dry-run`. Arrays replace the entire list. The window management reset (`config reset windows`) preserves the hold time and turn angle on the touch page. Use `config reset all` for all known theme preferences. Pipe `config export` into `config apply -` to import a saved set. Save a named snapshot with `snapshot create before-layout`, preview recovery with `snapshot diff before-layout`, then use `snapshot restore before-layout` or `snapshot delete before-layout`. Snapshots cover keys in `config list`.

With no display server, Qt Core validates and saves preferences for the next XP session (`pending_session`). A running XP desktop uses the primary taskbar's settings writer (`live`). A locked or ambiguous session stops the operation. Actions marked `session` need an unlocked desktop. Offline, `system.list` and `system.get` can read local Omarchy settings. The list marks session-dependent values as unavailable. `system.set` requires an unlocked Omarchy session. After updates, reconnect, rediscover the available operations and use `doctor --json` to diagnose changes to native interfaces. Update and login hooks prepare a matching frame when Hyprland headers or library versions change. If a running compositor or its loaded libraries have been replaced, the new module loads at the next compatible login.

Use `run OPERATION 'JSON'` or `run OPERATION -` for input over stdin. MCP accepts the same arguments through `run_action`, for example `{"action":"config.get","arguments":{"key":"windows.gap"}}`. Call `list_capabilities` with the operation name to inspect its schema. Theme tools include `get_theme_settings`, `set_theme_setting`, `apply_config` and `reset_config`.

| Task | Entry points |
| --- | --- |
| Theme Settings window | Run `omarchy-xp desktop settings` in an unlocked XP session or call `desktop.settings` through MCP `run_action` with the `desktop` scope. Pass `{"page":"resourceTab"}` to open Resources or omit the page to return to the current one. See `capabilities desktop.settings` for page IDs. |
| Desktop | `system.list`, `wallpaper.list`, `avatar.list`, `sounds.list`, `apps.list`, `tray.drawer`, `tray.set`. Pass a key from `desktop.icons` to `desktop.open`. Use `desktop.refresh` to refresh the desktop and `desktop.action` for volume, brightness and media controls. Pass the current ids as expected to `shortcuts.edit`. To undo a removal, supply the new ids as expected and the removed list to `shortcuts.undo`. |
| Windows and workspaces | Use both id and pid from `windows.list` with `windows.action`. Use `focus` to switch windows or `maximize` and `restore` to change the target independently of other maximized windows on that workspace. In the list, `fullscreen` is 1 for maximized and 2 for full screen. Grid choices include `2x2`, `3x2` and `3x3`. The middle cell requires three columns. Use `workspaces.action` to minimize or restore a group of windows and `workspaces.reorder` to change the workspace order. |
| Notifications and clipboard | `notifications.list` returns live notifications. Add `{"history":true}` for history. Use the current id and revision to close or activate a notification. Copy text with `clipboard.copyText` and paths with `clipboard.copyPaths`. Before pasting, pass items and mode from `clipboard.list` as expected and mode. |
| Edge shelf clipboard sources | Enable the Clipboard panel and Omarchy history in an unlocked XP session. Run `omarchy-xp clipboard sources` or call `clipboard.sources` with MCP `run_action`. Requires desktop and files. Results contain only the zero-based index in Omarchy history (newest first), type, source (inferred or unknown), appId and app. |
| Start menu | `menu.list` returns visible entries. Use a returned submenu as the next parent. Pass parent, id, revision and `confirm: true` to `menu.activate`. XP refreshes the menu before activating a selection. |
| Devices and resources | `system.about`, `input.list`, `devices.list`, `cables.list`. Read device settings before submitting before and draft. Use `resources.snapshot` with mode viewer for details and `resources.processes` to search, group and sort. Read available samples over 1, 5 or 15 minutes with `resources.history`. Freeze or resume the open viewer with `resources.pause`. |
| Explorer | `files.settings`, `files.configure`, `files.search`, `files.usage`, `files.help`. Use absolute paths. Configure a folder by path or a location of `computer`, `trash` or `search`. With rememberViews off, all locations use the global view. `files.open` accepts an app ID or a temporary folder layout. Choose `list`, `tiles`, `columns` or `split`. Only `split` takes `panes` (2–64) and `perRow` (1 to the pane count). Both default to 2. For five panes in rows of three, run `omarchy-xp files open '{"path":"/tmp","layout":"split","panes":5,"perRow":3}'`. MCP uses the same arguments with `files.open` and the `desktop` and `files` scopes. This leaves saved folder settings intact. `files.terminal` opens a terminal in the selected directory. |
| Preview and compression | `files.preview` and `archive.preview` read text, images, PDF pages and media chunks. Use step for the previous or next picture and member to select an archive entry. `files.compressImage` writes to a chosen destination. `files.compressImages` saves copies next to the originals. A maxEdge of 0 keeps the original dimensions. |
| Recycle Bin and undo | `trash.properties` returns counts and free space per volume. Review the unfiltered `trash.list` and pass its expected array with `confirm: true` to `trash.empty`. Only confirmed items with matching identities are removed. Pass undo items as steps to `files.undo`. Read `files.properties` for the file identity before replacing or erasing an item. |
| Services | Use filter with `tailscale.status` to find devices or users. Set state to all, online, offline or exit. Read preferences with `tailscale.settings`. Use filter with `mihomo.groups`, `mihomo.connections`, `mihomo.rules` or `mihomo.providers`. Pass the original index from the result when editing a rule. Mihomo reads MIHOMO_HOST, MIHOMO_PORT and MIHOMO_SECRET from the environment. Use `syncthing.folders` to list local sync folders and `localsend.discover` to find receivers. |
| ClamAV | Use `clamav.reset` to restore default scan settings. Pass pending, quarantine or handled as view to `clamav.history`. Omit view for all records. |
| Package terminal | With the `packages` scope and an unlocked XP session, call `packages.terminal` during a package operation to read recent output and its `revision`. Pass that revision, `confirm: true` and `text` (up to 4096 UTF-8 bytes) to `packages.input`. The JSON string `"y\r"` sends y and Enter. Read again after any input or output. Enter passwords in the GUI. |
| Package update details | Run `omarchy-xp packages updates '{"details":true,"source":"Pacman","filter":"curl"}'` or call `packages.updates` through MCP `run_action` with the same arguments. Omit source and filter to see all updates. Each item includes name, source, version and available. Sources may also report repository, description, downloadSize, installedSize and website. For Flatpak commit changes, installedVersion identifies the installed version. Check each source’s error for missing information. Omit details to get the original three-column arrays. |
| Maintenance | Filter `packages.list` by source, installation reason and keywords. Pass `confirm: true` to `packages.change`, `packages.batch` or `packages.upgrade`. Each batch target has a source, name and optional version. Inspect `mole.settings`, `clamav.settings`, `clamd.settings`, `freshclam.settings` and `lifecycle.doctor`. For `lifecycle.install` and `lifecycle.update`, use the lifecycle scope in an unlocked session and pass `confirm: true`. Set `desktopOnly: true` to defer cleanup of an older XP boot screen. Pass the clamd or freshclam revision as expected when editing. System commands require the usual account permissions. |
| Sample analysis | `virustotal.hash` computes a local SHA-256. Confirm hash lookup and file upload separately. Upload verifies the approved digest. Supply VT_API_KEY in the process environment, then query `virustotal.report` by id. |

For operations marked background, pass `{"action":"files.usage","arguments":{"path":"/absolute/folder"}}` to `jobs.start`. Use the returned id with `jobs.get`, `jobs.cancel` and `jobs.delete`. Archive jobs support `jobs.pause` and `jobs.resume`. The transition from `pausing` to `paused` confirms the worker has stopped processing. Check completed items after cancellation.

For LocalSend, start a `localsend.receive` job with an existing destination directory. Inspect progress for the sender and the files offered. Pass id and offer to `localsend.reject` to decline. To accept, pass both to `localsend.accept` with `confirm: true` and optionally a new destination. Verify the recipient fingerprint with `localsend.info` before sending.

### Agent setup

```bash
./luna install --agent-skill
omarchy-xp mcp --print-config
omarchy-xp mcp --print-config --allow theme --with-computer-use
```

The installer ships both Skills. The first command also registers [XP controls](../skills/omarchy-xp/SKILL.md) and [desktop control](../skills/omarchy-xp-computer-use/SKILL.md) in `~/.agents/skills` through the installation journal. Merge the printed `mcpServers` entries into your client. The combined configuration needs an unlocked XP desktop and available computer-use tools. Use Cua and computer-use-linux for visual checks and controls inside applications.

MCP defaults to public read access. Repeat `--allow` for each requested scope. Use `theme` for ordinary preferences, `rules` for input and application launch rules, and `desktop` for windows, the tray and Start menu listings. Activating a menu item also requires `menu`. It runs the configured menu command, which can include power actions and opening external applications. Other scopes are `system`, `devices`, `files`, `network`, `transfer`, `security`, `packages` and `lifecycle`. File access covers the account's files, including configuration. Scopes apply to that MCP process. Local CLI access uses the current account's permissions.

Notification content requires `desktop` and `notifications`. Activation also requires `menu`. Discover local Tailscale commands with `tailscale.help`. Running `tailscale.tool` requires `network` and `tailscale-tools`. For ClamAV, supply a new report path when scanning. Preview the sanitized prompt using `clamav.analysis`. Pass the same evidence and the prompt as expected to `clamav.askAgent` with `security`, `transfer` and `agent` permissions. Activating a notification, running a Tailscale tool and sending an analysis prompt each require `confirm: true`.

## Cua desktop control

### Using both MCP servers

Install Cua Driver and computer-use-linux with their usual package managers. From the checkout, the first command below optionally registers the [agent skill](../skills/omarchy-xp-computer-use/SKILL.md) in `~/.agents/skills`, including on existing installs. The second enables background input. The third opts into automatic Qt Widgets support. Run the commands from an unlocked XP session.

```bash
./luna install --desktop-only --agent-skill
omarchy-xp cua --input auto
omarchy-xp cua --qt-keys auto
omarchy-xp computer-use --status
omarchy-xp computer-use --print-config
```

Merge the printed `mcpServers` entries into a trusted client. Each stdio connection launches its own upstream executable. Pass through the desktop's PATH, Wayland, Hyprland, XDG runtime directory and D-Bus environment. Reload skills and invoke `$omarchy-xp-computer-use`. Other clients can import `skills/omarchy-xp-computer-use/` from the checkout or installed theme.

For compatibility work and acceptance tests, use the newest plain `cua-driver-rs-vX.Y.Z` from [Cua releases](https://github.com/trycua/cua/releases) and the latest [computer-use-linux release](https://github.com/agent-sh/computer-use-linux/releases/latest). Cua marks stable three-part versions as pre-releases to manage its shared repository. Verify the Linux checksums, specify both executable paths, then check the versions and tool lists using `--status` and the MCP handshake.

Discovery prefers stable mise aliases for `pipx:cua-driver`, `npm:@avifen/computer-use-linux` and the older `npm:@agent-sh/computer-use-linux`, then PATH. Use `--driver PATH` or `--linux PATH` to select a program. If discovery finds only one usable entry it prints that entry and reports the other on stderr. Reconnect and check tools after upgrades. Regenerate the configuration after a package rename, path change or change to startup flags.

| Task | How to use it |
| --- | --- |
| Existing apps | Run `list_windows` and match the PID, title and workspace. Prefer Cua element tokens. For pointer actions use the latest Cua window image and `delivery_mode: "background"`. Use computer-use-linux for additional semantic actions, background keys and independent verification. |
| New apps | `omarchy-xp computer-use --app PROGRAM ARG` enables GTK and Qt accessibility for a new process and asks Hyprland to place its first window on `xp-agent`. Single-instance apps can hand off to an existing window. |
| Terminals | `omarchy-xp computer-use --terminal report7 --cwd "$PWD"` starts a private Ghostty and tmux session. Send Unicode by window or TTY with `delivery: "background"`. Check the tmux route and terminal contents. Choose a distinct short name per task. Exiting the shell frees its directory. Detached sessions stay alive. |
| Web pages | `omarchy-xp computer-use --browser https://example.org/` starts a temporary guest browser, preferring Brave, then Chromium and Google Chrome. It opens a random loopback DevTools port. Use `browser_tab` on computer-use-linux to type in the focused field of a uniquely identified tab. Closing the browser cleans up its temporary profile. |
| Layout | `omarchy-xp computer-use --windows` reports decimal IDs, PIDs, logical pixels, work areas and foreground state. Use `--workspace ID PID N` to move an inactive window silently. For floating windows use `--resize ID PID W H` and `--move ID PID X Y`. XP verifies each change. |

Cua can start XP commands with `launch_app`, for example `{"name":"omarchy-xp","additional_arguments":["computer-use","--terminal","report7"]}`. A short command can finish before Cua identifies the window, yielding `launch_handoff_timeout`. Check the resulting windows before retrying. Use Cua for background pointer actions on Hyprland. After the one-time `background.retry_to_continue` notice, computer-use-linux may use foreground input for subsequent unsupported requests. Stop using routes with that fallback for background-only work.

**Temporary web tasks.** When a foreground window is acceptable, use Cua with a supported system browser such as Chromium on Arch. Call `browser_prepare` with `{"session":"web","allow_launch":true,"profile":{"mode":"isolated_new"}}`. Find the window by `prepared_pid`. Use `get_browser_state`, `browser_navigate` and page actions in the same session. Call `end_session` to release the temporary browser. Cua 0.82.1 may focus the new window even with background delivery. To preserve foreground focus or use computer-use-linux alone, launch the XP guest window as described above. XP theme changes refresh Omarchy policies in the running guest browser.

**Browser permissions.** Local programs can access the debugging port while the guest browser runs. Cua 0.82.1 may request permission to attach to a Brave guest window opened by XP. With explicit permission, use `omarchy-xp computer-use --print-config --grant-existing-profile`. This optional grant applies to existing profiles accessible to that Cua runtime, including personal profiles. Pass the same `pid`, `window_id`, `session` and `"strategy":{"kind":"existing_profile"}` to `browser_prepare`. Bind the window again and verify an exact match and write access before fetching tabs.

Check `linux_pointer_routes` in `omarchy-xp computer-use --status`. The Linux driver reports `abs_pointer` when it detects access to the absolute pointer device. The `portal` route requires RemoteDesktop and screen sharing consent. Use AT-SPI actions for `[]` and check the driver's `doctor` for `null`. On Hyprland, a coordinate click moves the shared pointer. Map the image to the original `coordinate_width` and `coordinate_height` from `screenshot`, then verify the effect with a fresh image or control state.

### Taskbar and desktop layers

Find the target monitor’s `omarchy-bar` PID with `hyprctl -j layers`. Pass it to computer-use-linux’s `get_app_state`. For large trees use `get_tree_page` with the same `snapshot_id`. Match the name, role, parent and `showing` state. Send only the current `snapshot_id`, `element_index` and advertised `action` to `perform_action` to avoid a window focus request for a layer. Use `Toggle` for Start or a tray menu and `Press` for menu items and settings tabs. Sliders accept `Increase`, `Decrease` and `set_value`. Read a fresh tree after opening a popup, switching pages or changing a value.

For desktop layers, use Cua 0.82.1's `get_desktop_state` to capture the primary screen. Use foreground `click` with `"target":{"kind":"desktop","display_id":"primary"}`. Add `button: "right"` for a right click or `count: 2` for a double click. The receipt can arrive before the screen updates. Capture another frame to verify the result before retrying. With the settings window focused, Cua can cycle pages with `Ctrl+Tab`. When the full Logitech view hides the sidebar, use **Quick settings** to bring it back.

### Qt Widgets background keys

This feature defaults to off. Run `omarchy-xp cua --qt-keys auto` to open a temporary Qt window on the inactive `xp-key-check` workspace. XP uses the selected Cua driver's `run_steps` to send F6, Ctrl+K and Left to that exact window with a private test configuration. The test app must receive the sequence in order. XP checks the active window, workspaces and pointer position before and after the test. For a custom driver pass the same `--driver PATH` to the test, status and configuration commands.

| Mode | Scope |
| --- | --- |
| `--qt-keys auto` | On window open, close and configuration reload, match programs using the same system Qt 6 Widgets libraries, Wayland client and platform plugin. |
| `--qt-keys xp` | Limit matching to the XP file manager executable and its standalone tools. |
| `--qt-keys off` | Remove XP's additions and clear the preference. |

In `--status`, `cua_qt_keys.status` equals `ready` when the XP test window passed the background key check. `paths` lists the executables XP added. The `xp_qt_listed` field in `--windows` identifies their windows. XP matches third-party apps by their loaded libraries. Verify the result of each action in the actual app. In an isolated session, Cua's individual tools edited text and moved the caret in a hidden FeatherPad 1.6.4 window. On a visible window, computer-use-linux read back the same text after a Cua Live batch.

In My Computer, use `Ctrl+L` for the address, `Ctrl+K` for the filter and `Alt+Left`, `Alt+Right` or `Alt+Up` to go back, forward or up in the background. Third-party programs may accept ordinary keystrokes while skipping window shortcuts. Check the intended field before entering text.

Cua applies exceptions to entire executables across connections sharing the configuration. XP verifies the installed file manager against its journal before allowing its optional Syncthing WebEngine dependency. Automatic matching skips third-party Qt Quick and WebEngine apps, XWayland, common shared interpreters, processes with multiple mapped windows and instances whose runtime XP cannot verify. Launch new programs after enabling input. Internal focus, dialogs and custom controls can affect key delivery.

XP maintains a marked block in `$XDG_CONFIG_HOME/cua-driver/hyprland-apps.txt` (default `~/.config/cua-driver/hyprland-apps.txt`) and saves the initial text in its private installation record. It preserves existing entries, comments, line endings and later edits. Removing a managed path manually excludes it until you turn the feature off. Cua limits this file to 64 KiB. XP reports conflicts and keeps the file intact when links or damaged markers obscure ownership.

Leaving XP, disabling input, upgrading or uninstalling withdraws managed entries. Returning to XP or re-enabling input restores the saved mode. Omarchy updates, session changes and window events trigger checks. A changed driver, plugin session, test program or Qt library requires another test. `paused` means suspended, `failed` means a check failed, and `stale` means the current state differs from the record. Verify the unlocked session, driver version and v3 input, then retry the chosen mode.

### Background tasks by application

On Hyprland, Cua can handle clicks across workspaces, Chinese text in accessible form fields and authorized browser pages on its own. Choose the input method for each target.

- **Qt 6** — Request `tree_format: "elements"` in `get_window_state`. Use the current `element_token` with `set_value` to replace text. After toggling a checkbox, omit `since` and read `selected` again. Prefer Cua's background `press_key` or `hotkey`. On `client_drops_background_keys`, try a semantic action first. If a key is essential, the Linux server's Hyprland `press_key` route requires a US keyboard layout.
- **Ghostty** accepts up to 4096 ASCII bytes per background text action on Hyprland with Cua 0.82.1. To enter Unicode with Cua alone, target the private tmux session created for this task with `--terminal`. Send `Ctrl+B`, then `Shift+;`, and confirm the tmux prompt in a screenshot. Encode one line of printable text as UTF-8 hexadecimal bytes. For example, `send-keys -H e4 b8 ad e6 96 87` types “中文”. Press Enter once to submit to tmux. Check the resulting terminal input before sending a separate Enter to execute it. With computer-use-linux, send Unicode directly by window or TTY and verify the tmux route.
- **Brave** — Use Cua `browser_type` for Chinese text and check `value_readback`. For arrow keys handled by the page, use the Linux server's `press_key` with `browser_tab`. Verify the `devtools-tab` route and the page response.

Upgrades retain skill registration. Uninstall removes managed files and preserves later edits. Existing unrelated skill directories are protected. Changing themes deactivates the XP launch rules. The client owns its MCP connections and open apps have their usual lifetimes. Omarchy update and login hooks restore missing managed rules. After kernel or desktop updates check `--status`, Cua's `health_report` and the Linux server's `doctor`. Input compatibility checks are described below.

### Optional Cua Live

`omarchy-xp computer-use --status` reports the selected driver version (`cua_version`), advertised Live support (`cua_live_supported`) and current input plugin readiness (`cua_input_v3`). Check the actual tool list after connecting.

**Regenerate the configuration and reconnect when upgrading from 0.73.7 to a version that lists grouped tools by default.** XP checks the driver manifest and adds `--legacy-mcp` to `cua` so clients can discover `list_windows` across workspaces, `launch_app` with arguments and the other individual tools.

If `cua_live_supported` is true, you can also enable Live alongside the individual tools.

```bash
omarchy-xp computer-use --print-config --cua-live
```

Merge the entries into your client. Alongside `cua` and `computer-use-linux`, the client starts `cua-live` as a second direct connection to the same official driver. Each Cua process owns its sessions and tokens. Only `cua` receives the optional `--grant-existing-profile` permission. For a standalone Live entry use `omarchy-xp cua --print-config --live` with an optional `--driver PATH`. Disconnect and remove the `cua-live` entry in your client to disable it.

- **Visible windows** can use Live. List and select a PID with `apps`, then observe with `computer`. Submit up to 12 actions per single-use `view`. Use `expect` for text or `wait_for` for a visual or window change. Check which actions ran after any interruption. Finish with `computer({"stop":true})`. Clients supporting resource subscriptions can display `cua://live/preview`. Take input coordinates from the current action view.
- **Check exact windows** with `omarchy-xp computer-use --windows --cua-live`. XP matches Cua's on-screen list against Hyprland by both PID and window ID. Check `cua_live_candidate`, then confirm the selection with `apps` and `computer` in your connection. When clients expose `_meta["ai.cua/live"]`, check `completed`, `unattempted` and `missing_receipt` against the actual result in the app.
- **Other workspaces** use the individual `cua` tools first. In 0.81.1 and 0.82.1 both `apps` and `--pid` require visible windows. Live reported `sampled` capture on Hyprland. To show a new app on the current workspace use `omarchy-xp computer-use --on-screen --app PROGRAM ARG`. XP requests a floating first window without initial focus. Check focus after launch. Plain `--app` defaults to `xp-agent`.

### Connect directly to Cua MCP

With XP active and the session unlocked, run `omarchy-xp cua --print-config` in a desktop terminal. If you have several drivers, add `--driver /path/to/cua-driver` to select the one your client uses. Copy the resulting `command`, `args` and `env` into a trusted client's stdio connection. The generator exits and the client runs the official Cua package directly. Start the client with the Wayland and D-Bus environment of the intended Hyprland session.

For a mise-managed `pipx:cua-driver`, use the following command. It selects the package's stable launcher. Reconnect MCP after a mise update to start the new version. Older configurations pointing inside `site-packages` can break when the Python version changes.

```bash
omarchy-xp cua --print-config --driver "$HOME/.local/share/mise/installs/pipx-cua-driver/latest/bin/cua-driver"
```

The driver needs native Wayland and `mcp --direct` support. The configuration sets `CUA_DRIVER_RS_ENABLE_WAYLAND=1` for that process. Cua manages its local daemon's control events and shared-memory frames internally. XP uses standard MCP stdio for direct connections.

### Enable native Hyprland input

Background pointer input needs the optional `cua-hyprland-plugin` module built for the running compositor and its libraries. XP defaults to input off. Choose a mode before starting the target apps.

- Run `omarchy-xp cua --input auto` for **automatic recovery**. XP prefers a loaded module or the distribution loader. If neither provides a module, XP downloads Cua's official 0.82.1 plugin source, verifies SHA-256 and builds it as your user. Sources and builds stay in `~/.local/state/omarchy/luna-install/cua-plugin/`. The first build needs network access, curl, GCC with C++26 support, CMake, Ninja or Make, and development files for the installed Hyprland.
- For **manual loading**, run the Omarchy package's `cua-hyprland-plugin-load` in each graphical session where you need it. Run `omarchy-xp cua --input on` once to enable input.

Automatic mode prepares a local rebuild after Omarchy updates when the installed packages, Hyprland executable or version header change. If an update replaced the running compositor or its libraries, sign out and back in. On login and on returning to XP, the hooks check the session, lock state, ABI and v3 input channel. Inspect the result with `hyprctl -j cua:status`. If the new API is incompatible with the source, retry `omarchy-xp cua --input auto` after a compatible package or XP release arrives.

Existing input settings owned by other configurations retain control. Leaving XP withdraws the theme's input setting. Run `omarchy-xp cua --input off` to disable it and cancel automatic recovery. Uninstalling XP removes the managed hooks, preference and local builds. The module and inactive virtual devices can stay resident until logout.

**The MCP client owns a direct connection.** The plugin refuses input while locked. Cua's own desktop and accessibility capabilities remain available to the client after leaving XP, disabling the plugin or uninstalling XP. For automatic shutdown on detection of a lock, theme change or uninstall, use the supervised stdio command `omarchy-xp` with arguments `["cua", "--driver", "/path/to/cua-driver"]`. Reconnect after unlocking or returning to XP.

### Actions and verification

The client can see the entire desktop and interact with third-party apps in this session. **Foreground actions move your pointer and can change focus. Keystrokes go to the focused control.** Leave the keyboard and mouse free during these actions.

1. Call `get_desktop_state` and check that the target is visible in the latest screenshot. It includes desktop layers such as Start and the taskbar.
2. For `click`, `drag`, `scroll`, `press_key` and `type_text`, use `{"target":{"kind":"desktop","display_id":"primary"},"delivery_mode":"foreground"}` to target the primary display. Omit `pid` and `window_id`. Click at coordinates from the primary display screenshot. Take a fresh screenshot whenever a popup appears or focus changes.
3. Check the result after each action. Ghostty can drop characters when typing mixed English and Chinese in a batch. Try `delay_ms=20` with `type_text` and verify the text before submitting.

Find a window with `list_windows` and pass its `pid` and `window_id` to `get_window_state`. Try `tree_format="elements"` and `timeout_ms=6000`. AT-SPI controls such as **New Tab** in **My Computer** support background activation with an `element_token`. If two windows in one process share a title, navigate one to a different folder and read again.

With v3 enabled, `bring_to_front` can activate a window across workspaces. To move a visible floating window use desktop `drag` on the title bar. Drag the lower right corner when border resizing is enabled. For background pointer actions, read the window screenshot first and use window coordinates with `delivery_mode="background"`. Background keys require the app to bind the plugin's virtual input devices. Try element actions if you see `client_not_bound` or `client_drops_background_keys`. Hidden window screenshots can lag behind changes, so verify control values or app output.

## Files and archives

Double-click **My Computer** for favorites and drives, or press Super+Shift+F for your home folder. Super+Alt+Shift+F opens the current terminal directory. Press F1 for shortcuts.

| Task | Controls |
| --- | --- |
| Commands | F10 opens the menu. Alt plus a menu access key opens that submenu. The gear shows or hides the standard toolbar and keeps your saved button order. |
| Navigate | Ctrl+L edits the path, Backspace goes up, Alt+Left goes back. F9 toggles the sidebar and Ctrl+H shows hidden files. |
| Manage tabs | Ctrl+T opens a tab, Ctrl+W closes it and Ctrl+Shift+T reopens the last closed tab. Middle-click a folder to open it in a tab. |
| Find files | Use / or Ctrl+K to filter by name, including patterns like `*.webp`. F3 or Ctrl+F searches names and contents. Esc stops a running search. |
| Preview | Space opens images, audio, video, PDF or text previews. Office previews extract text. Press Space or Esc to close. |
| Transfer | Drag with Ctrl to copy, Shift to move or Ctrl+Shift to create a shortcut. Ctrl+Shift+C copies paths. Esc cancels an operation and Ctrl+Z undoes recoverable changes. |
| Delete | Delete moves items to the Recycle Bin. Shift+Delete permanently deletes after confirmation. Clear filters before emptying the bin. |

Add a favorite and drag it in the sidebar to reorder it in Start. Each folder remembers its view.

### Image Hosting, Reduce File Size and Format Converter

Select files and right-click **Image Hosting**, **Reduce File Size** or **Format Converter**. You can also open these tools from the toolbar or the Tools menu and click **Add Files**.

- In **Image Hosting**, choose **Destination…**. Connect to a local upload service (default port 36677) or choose the on-demand engine and click **Configure destination** to install it and set up an account. Leave the provider and profile blank to use the configured defaults. The local service access key lasts only for this window.
- Under **Before upload**, leave both boxes clear to upload originals. **Reduce File Size** keeps supported image, video, audio and PDF formats by default. ZIP and 7z are available for any file. **Format Converter** changes the format and uploads matching originals directly. Select both to encode each file once with the quality and size settings available for the target format. This also compresses files already in that format.
- Select a row to set options for its file type. Check **Status** and click **Upload**. The destination determines accepted types and sizes. Converting formats can increase file size. For audio and video, choose **Smaller** to prioritize size. Failed or unsupported conversions stay in the list. The app cleans up temporary copies after each upload, error or cancellation. To upload individual PDF pages, export them locally first.
- Successful links go to the clipboard in list order, one per line. Select a row to see the full result. **Upload remaining** skips files with links. Cancelling stops the queue. Files already delivered stay at the destination.
- In **Format Converter**, select a row or switch file types to set the **Output format** for each group. Check the **Status** column, then click **Convert**. The converter skips unsupported files and those already in the chosen format. It keeps the original dimensions by default and changes the extension, for example from `trip.png` to `trip.webp`.
- In **Reduce File Size**, choose a format and quality for each file type, then click **Compress**. Copies have a `-compressed` suffix. Both tools save copies beside the originals, number duplicate names and keep completed copies if you cancel.
- Pictures can be saved as JPEG, WebP, PNG, AVIF, HEIC, TIFF, BMP, GIF or PDF. Animated pictures use the first frame. JPEG uses a white background. Qt handles common formats. Install ImageMagick and libheif as prompted for additional formats.
- FFmpeg converts video to MP4, WebM, MKV or MOV using the first video and audio tracks. For MP4, MKV and MOV, **Format Converter** tries to copy the original streams with **Higher quality** and **Original dimensions**. It re-encodes incompatible streams. Extract MP3, M4A or WAV audio, or convert audio files to those formats, Opus, Ogg or FLAC.
- Ghostscript compresses PDFs, exports text or DOCX from the text layer, or writes numbered JPEG or PNG pages to a new local folder. LibreOffice exports documents, spreadsheets and presentations to PDF and converts between common Microsoft Office, OpenDocument and text formats. CSV exports the active sheet.
- In **Reduce File Size**, ZIP and 7z create one archive per file. Use **Create Archive** for a single archive containing the whole selection.

### Network drives and file chooser

Use the top bar to switch between List, Tiles, Columns and Split. In Columns, select a folder to open the next level on the right. Use the arrow keys to move between levels. In Split, choose columns, rows, a 2 × 2 grid or **Custom split** for 2–64 panes. The last row holds any remaining panes. Click a pane or use F6 and Shift+F6 to change focus. Drag between panes to move files or hold Ctrl to copy. Ctrl+Z undoes recoverable operations.

Under **Network Drives**, choose **Connect to Server…** and select FTP, SFTP or WebDAV over HTTP or HTTPS. Enter the address and path, then supply credentials when prompted. Install the appropriate GVfs backend and the GVfs FUSE service. SFTP uses OpenSSH. On Arch Linux, `gvfs-dnssd` provides the WebDAV backend.

For S3, create a remote with `rclone config`, select **S3 / rclone**, then choose the remote and enter the bucket path. Mounting requires FUSE.

Apps using the XDG Desktop Portal file chooser can open and save files, select folders, filter by type and select multiple items through Luna. Each app determines the available actions. Apps using their own dialogs or direct toolkit file pickers control their own interface. Switching themes or uninstalling restores the previous portal configuration.

### Encryption and Privacy

In **My Computer**, click the gold key on the toolbar, choose **Tools → Encryption and Privacy → Encryption Control Panel**, or run `~/.local/state/omarchy/luna-files/luna-files --privacy`. The panel shows which tools are ready. Right-click a selection on the desktop or in My Computer to act on it directly from **Encryption and Privacy**.

Luna uses existing installations first. On first use, confirm installation of a missing component to continue. Pacman provides age and VeraCrypt. Luna downloads Cryptomator CLI and Desktop separately from the official releases, checks each download and installs it for the current user. Encryption and copy operations keep the originals.

#### Files (age)

- **Encrypt** one or more files with a passphrase, recipient public keys, identity files or plugins. SSH keys, post-quantum protection and ASCII armor are available. Encrypt files individually or combine files and folders into an encrypted TAR archive.
- **Decrypt** by double-clicking a `.age` or `.age.txt` file and choosing the output path. Leave the identities list empty for a passphrase or add the matching identities or plugins. Double-click a decrypted TAR file to browse or extract it.
- **Keys** in the control panel (`~/.local/state/omarchy/luna-files/luna-files --age`) generates classic and post-quantum identities, supports passphrase protection and exports public keys. **Inspect** reads the header and estimated sizes with `age-inspect`. Plugins must be available on your system.

#### Vaults (Cryptomator)

- **Create or add** by right-clicking files and choosing **Vaults (Cryptomator) → Add to new vault…** or **Add to existing vault…**. Enter a new folder path and password for a new vault. Adding files requires a writable FUSE mount. For an empty vault choose **File → New → Cryptomator vault…**.
- **Unlock** by double-clicking a vault folder, `vault.cryptomator` or `masterkey.cryptomator`. Copy files out of the mount to save decrypted copies. To browse the encrypted directory, right-click it and open it in a new tab. Vaults stay unlocked after closing the file window. Open the control panel (`~/.local/state/omarchy/luna-files/luna-files --cryptomator`), select a vault and click **Lock**. If the mount is busy, close open files and retry.
- **Mount options** include a custom FUSE mount point, read-only access, disabling execution, GIO and local WebDAV. The native panel works with format 8 vaults protected by a local password. Use **Cryptomator Desktop…** to manage passwords, recovery keys and other vault types. Lock vaults opened by Desktop in that application.

#### Volumes (VeraCrypt)

Choose **Tools → Encryption and Privacy → Volumes (VeraCrypt) → VeraCrypt Control Panel** or run `~/.local/state/omarchy/luna-files/luna-files --veracrypt`.

- **Open a volume** by double-clicking a `.hc`, `.veracrypt`, `.vc` or `.tc` file in My Computer or on the desktop. For other names, including files without extensions, right-click and choose **Volumes (VeraCrypt) → Mount and open with VeraCrypt…**. The installed version determines format support.
- **Create a volume** by selecting files and folders, then right-clicking and choosing **Volumes (VeraCrypt) → Add to new encrypted volume…**. Check the path, suggested capacity, encryption algorithm, key derivation and file system. Follow VeraCrypt’s prompts to set a password and unlock the new volume. For an empty volume, choose **File → New → VeraCrypt volume…**.
- **Add to an existing volume** with **Volumes (VeraCrypt) → Add to existing encrypted volume…**. Select a mounted volume and click **Add here**, or select a container or device and click **Mount and add**. Both workflows copy items to the root of the volume and keep originals in place. Keep both copies or skip a name conflict. Press Ctrl+Z while the volume is mounted to undo the copy.
- **Manage mounts** in the control panel. Choose a slot or read-only access before mounting. Use **Mount options** to specify an empty mount folder, use the backup header or change kernel driver options. Set PIM, keyfiles and hidden volume protection in VeraCrypt. Check free space and properties, close files in use, then click **Dismount** or confirm **Dismount all**.
- **Volumes** and **Tools** provide device and favorite mounting, password, PIM and keyfile changes, header backup and recovery, keyfile generation, security tokens and self-tests. Choose **Open VeraCrypt…** for the official hidden volume and device wizards, favorites manager, benchmarks and preferences. Press F5 to refresh the panel afterwards.

### Archives and file tools

- Use **Compress and Extract** on the toolbar to open an archive, or select files first to create a ZIP, 7z or TAR archive. ZIP and 7z support AES-256. For split 7z archives, keep all parts together and open `.7z.001`. Double-click an archive to browse, test or extract it. Drag files into supported single-volume archives to add them.
- **DiskTree** maps disk usage. Double-click to descend, Backspace to go up and Space to mark items. Press C to review marked files before removal.
- **LocalSend** opens the [local transfer panel](#localsend). Select files or folders first, or use **Send To → LocalSend**, to start on the Send tab.
- **Syncthing** opens the official panel served by the local user service. Use its own controls for devices, shares, versioning, connections, logs and advanced options. Starting from a folder can prefill its path. Enable the GUI on a loopback address. The embedded view requires Qt WebEngine Widgets at build time. You can also open the panel in a browser. **Mole** shows cleanup previews and history. Its own configuration controls cleanup scope. When an optional component is missing, review the installation prompt or decline to return to your files.

### LocalSend

- LocalSend starts in the background when you sign in to XP or switch back to it. Incoming files open a separate window even after you close Explorer and the panel. **Stop** on the **Receive** tab pauses receiving until you choose **Start**, including across sign-ins.
- On another device, add this computer from LocalSend’s **Send** screen or enter the IP and port shown on this computer’s **Receive** tab. Replace any favorite saved with an older temporary certificate once. The new identity survives restarts and name changes.
- **Send** accepts files, folders, text and clipboard images. Drop items on the panel or paste with Ctrl+V. Folder transfers keep relative paths and skip nested symlinks. A batch can contain up to 4096 files. Choose nearby devices or enter an IP, IP:port or `#number` on the same subnet. Enable **Multiple devices** to send to several recipients in sequence.
- Select an HTTPS device and click **Add favorite** to verify and save its identity. Favorites stay listed offline. Edit the local name or endpoint, or remove the favorite. Address updates require the same certificate.
- Review requests, select or rename individual items and choose a destination. Downloads is the default. Duplicate names get a number. Copy short messages directly or open files, view messages and copy paths in **History**. Removing history entries keeps the files.
- To receive files automatically from a favorite, save the sender on this computer’s **Send** tab. In **Settings → Quick save**, choose **Verified favorites only** and click **Apply**. Once the sender presents the matching HTTPS certificate, the window shows progress and saves the files automatically. You can cancel or choose another folder if the destination is unavailable or full. Other senders and message previews still require approval. **Close after receiving files** closes the window automatically after showing the result.
- **Receive via link** and **Share via link** let a browser upload or download files. Choose a local address and copy the link or scan the QR code (requires `qrencode`). The browser may ask you to confirm a self-signed certificate. You can set a download PIN. Uploads use the receive PIN. Requests require approval by default. Close the sharing window to revoke access.
- In **Settings**, choose the destination, PIN, quick save policy, history, auto finish, browser permissions, SHA-256 checksums, device details, port, interface, timeout, encryption and multicast group. Click **Apply**. A receive PIN applies to favorites too. Discovery uses UDP 53317 and `224.0.0.167` by default. Transfers use HTTPS on TCP 53317. Use matching discovery settings on your devices.

The private identity, preferences, favorites and up to 500 recent receive entries live under `$XDG_CONFIG_HOME/alextjy.luna/localsend/` (normally `~/.config/alextjy.luna/localsend/`). **Restore defaults** and **Apply** reset preferences. To reset the identity as well, switch away from XP, move this directory aside, then switch back and add the computer to favorites again.

## Resource monitor

Hover over the readings at the right end of the taskbar for half a second to see CPU, memory, network totals and disk rates. Right-click to choose metrics or change the single-click action. To restore hidden readings, search settings for `btop`. Missing sensor data appears as `--`.

![Taskbar preview with sample readings](media/resource-preview-en.png)

Click the readings once to open **Resource Viewer** by default. Choose a device or a 1, 5 or 15 minute history. The viewer and taskbar share the selected network interface and sampling interval. Press Ctrl+F to find a process by name, PID or user. F5 or Pause freezes both the viewer and `resources.history` while the visible taskbar continues updating. Pausing, minimizing, switching away from the workspace or closing the viewer stops process scans.

Background sampling stops when the screen locks or all views that use the readings are hidden. History may have gaps when sampling resumes. For a fresh reading, use `resources.snapshot` or `resources.processes` through the CLI or MCP.

The graphs show averages and peaks. Hover to inspect individual samples. Utilization turns orange at 70% and red at 90%. Temperature thresholds are 80°C and 90°C. Process CPU figures are system-wide. Cell colors start at 50% and 90% of one core, 5% and 15% of physical memory or 10 and 100 MiB/s for disk I/O. Filter by owner or activity, inspect parent and child processes, or copy a command line. Terminating a process requires confirmation and permission.

Luna reads GPU counters when the taskbar shows a GPU metric, the hover preview is open or the viewer is updating. On Intel Xe and i915, it estimates the busiest engine from accessible DRM clients and discovers new clients every ten seconds. On NVIDIA hardware it can query the local `nvidia-smi` tool.

## Networks and devices

- **My Network Places** uses local Tailscale services. When connected, your device appears in the list with “This computer” after its name. Press Ctrl+F to find a device, Ctrl+C to copy its address and F5 to refresh local status. Names follow the admin console once changes reach this client. Disconnect for a temporary break. Logging out invalidates the device key.
- **Broadband Connection** connects to a local Mihomo controller at `127.0.0.1:9090` by default. Match the loopback address and port to `external-controller` and enter the API secret if configured. The window keeps the secret for the current session. Double-click a node to switch new connections.
- Search settings for **Logitech** to use the OpenLogi desktop client inside the settings window. Install `openlogi-bin` from the AUR and `xorg-server-xvfb` from the official repositories using Package Manager. Start the service when prompted. If OpenLogi is already open separately, close that window and press F5. With **Follow system** selected, OpenLogi uses the Omarchy display language.
- Select a device to edit button assignments on its image, app profiles, the Actions Ring, pointer and wheel behavior, Easy-Switch, keyboard, lighting, audio or camera controls. Pages depend on the model and Linux support. OpenLogi downloads matching artwork and hotspots by default. Manage downloads and the cache under **Settings → Assets**. Use **Add Device** for receiver pairing and **Flow** for multiple computers. **Back** closes a secondary window. On small screens choose **Actual size** to scroll or **Fit to window** to see the whole page.
- To record shortcuts used by Theme Settings, such as Ctrl+F, Ctrl+Tab or F5, select **Send all shortcuts to OpenLogi** before clicking **Record**. Clear the checkbox to restore the settings shortcuts.
- OpenLogi handles saving in the full editor. Leaving the page or locking closes the embedded client. The agent continues to run. **Quick settings** needs only the CLI and agent for battery, DPI, report rate, SmartShift and Fn lock. Use **Apply** or **Undo changes** there. Uninstalling the theme keeps OpenLogi's settings. [See quick settings with sample devices](media/openlogi-en.png).

## Packages and ClamAV

Open **Package Manager** from Start to search installed packages, inspect dependencies and review updates. Ctrl+F searches names and descriptions. Press Enter to search available packages with the same terms. The source list reflects installed tools and can include Pacman, AUR/local packages, mise, plugins, npm, uv and Flatpak.

In **Updates**, select a package to see the full version change and source in **Update details**. Some sources also report the repository, download size, size after update, description and website. Flatpak shows the commit change when the version stays the same. Use Ctrl+F to filter by name, version, source, repository or description. Select several packages to compare their versions.

During a package operation, type in **Interactive terminal** and press Enter to submit. Use your input method, Tab, arrow keys and Backspace. Right-click **Paste** or press Ctrl+Shift+V or Shift+Insert to paste without line breaks or control characters. Ctrl+C interrupts the foreground process. Switch to **Full output** to select and copy text.

Choose **AppImage → Install AppImage…** and select a local file. Review the name and icon, then choose **Install**. Package Manager keeps the original and adds a Start menu shortcut to an executable copy under `$XDG_DATA_HOME/omarchy-xp/appimages` (by default under `~/.local/share`).

- **General** shows the version and update source when available. You can change the name and icon, add a desktop shortcut or launch at login. Choose whether to follow global update settings, check for updates and install manually, or update from file only.
- **Launch** follows the app’s terminal preference by default. You can override it, choose a working directory, supply arguments such as `--title "My Editor"` and set one environment variable per line, such as `QT_QPA_PLATFORM=wayland`. The shortcut stores these values as plain text.
- **Preset** can save your desktop shortcut preference, terminal mode and update method after a successful installation. Optionally include arguments and environment variables. Future installations load this preset automatically. Each app keeps its own name, icon, working directory and login preference.

Select one AppImage in **Installed packages** or **Updates** and choose **Edit settings…** in the details pane or the right-click menu. The dialog opens with the app’s current settings. You can rename the app, change its icon, or edit its launch and update options. Choose **Preset → Apply general preset** to replace only the fields saved in the preset. Review the changes in **General** and **Launch**, then choose **Save** or **Cancel**.

Check **Save as the general preset** to reuse this app’s settings for future installations. To clear the preset, choose **Restore defaults**, check **Save as the general preset**, then choose **Save**. You can reapply a new preset to other installed apps individually.

Updates keep each app’s settings. A short checksum identifies each build. Select the installed app to **Update from file…** or **Uninstall**. Uninstalling removes the managed copy, shortcuts and login entry. Apps installed this way remain available after switching or removing the theme.

Press F5 to check for updates. Apps with embedded HTTPS `zsync` or `gh-releases-zsync` information support individual, source-wide and bulk updates. For other apps, choose **Update from file…**. Package Manager uses curl to download the full release and checks its size, checksum, architecture, update source and GitHub SHA-256 when available. If verification fails, you can keep using the installed copy. See **Errors** or **Full output** for details.

Automatic installation is off by default. In **Omarchy XP Theme Settings → Updates and cables → Software updates**, enable **Automatically install AppImage updates on AC power**. Scheduled checks then install supported updates while the desktop is unlocked and plugged in. Select **Manually** to pause the schedule. F5 only checks for updates.

Open **ClamAV** at the bottom of Start to check protection status and scan files. If missing, confirm the Pacman installation prompt to install it.

[Contributing](../CONTRIBUTING.md) · [Security reports](../SECURITY.md) · [Original artwork and implementation references](guide.md#来源) · [Third-party notices](../THIRD_PARTY.md)
