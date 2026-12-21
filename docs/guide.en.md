# Omarchy XP user guide

[Home](../README.en.md) · [中文手册](guide.md) · [Video demo](media/demo.mp4) · [Changelog](../CHANGELOG.md)

| Task | Jump to |
| --- | --- |
| Set up or remove XP | [Requirements](#requirements) · [Install options](#install-options) · [Diagnostics and recovery](#diagnostics-and-recovery) |
| Personalize your desktop | [Start and taskbar](#start-and-taskbar) · [Theme settings](#theme-settings) · [Windows and gestures](#windows-and-gestures) |
| Manage files and devices | [Files and archives](#files-and-archives) · [Encryption and Privacy](#encryption-and-privacy) · [Resource monitor](#resource-monitor) · [Networks and devices](#networks-and-devices) · [Packages and ClamAV](#packages-and-clamav) |

## Requirements

Use an unlocked Omarchy 4.x session with Omarchy Shell. The [desktop preview](media/preview-en.png) was captured on Omarchy 4.6.1 with Hyprland 0.57.2. The installer checks local dependencies and suggests a pacman command for missing packages.

- **Build tools** include GCC with C++23 support, pkg-config, CMake 3.21 or later, Make or Ninja, Hyprland development files matching your running compositor, libei (`libeis-1.0`) and GLib (`gio-unix-2.0`).
- **My Computer** uses Qt 6.8 or later with Widgets, Concurrent, D-Bus, Network, Multimedia Widgets and PDF Widgets, plus llhttp, libtsm 4.1 or later and OpenSSL 3 or later. Archive codecs build from bundled sources.
- **Live previews** use Qt Quick, Wayland client libraries, wayland-scanner and wayland-protocols. The Arch packages include `qt6-declarative`, `wayland` and `wayland-protocols`. A window that cannot supply an image shows its app icon.
- **Desktop tools** include Python 3.11 or later, GNU coreutils, util-linux for `lsblk`, wl-clipboard and Pillow. WebP uses qt6-imageformats, video thumbnails use ffmpegthumbnailer and media playback uses a Qt Multimedia backend.

## Install options

The download script needs curl and Python 3.11 or later. To use a published release, expand **Install a published build from GitHub Releases** under [Install](../README.en.md#install). To inspect the installer before running it or select specific options, download the script in a terminal as your regular user.

```bash
curl -fsSLo install.sh https://raw.githubusercontent.com/alextjy/Omarchy-XP/main/install.sh
```

Review the file, then run it from that directory. This example installs the desktop and skips the boot image rebuild.

```bash
bash install.sh --version 1.6.0-rc.2 --desktop-only
```

| Option | Effect |
| --- | --- |
| `--version 1.6.0-rc.2` | Select a release by version, omitting the leading v. By default the installer selects the latest stable release, or the highest published RC until the first stable release. |
| `--desktop-only` | Install the desktop components without updating the boot image. |
| `--non-interactive` | Check sudo access for boot changes without prompting. The check fails if authorization is required and unavailable. |

The installer verifies the downloaded archive against SHA-256 checksums. A full install on systems using Quickshell's `omarchy-splash` calls `omarchy-update-boot-splash` through sudo. Changing themes later switches the splash colors. Disk unlock and system messages use Omarchy's own prompts.

### Offline installation

1. Prepare the [dependencies](#requirements) and a local checkout. Alternatively, download `omarchy-xp-1.6.0-rc.2.tar.gz` and `SHA256SUMS` from the same [GitHub release](https://github.com/alextjy/Omarchy-XP/releases).
2. For a release archive, place both files in one directory. Run `sha256sum -c SHA256SUMS --ignore-missing` there and check for an OK result for that archive before extracting it. If verification fails, download both files again.
3. From the extracted source directory or checkout, run `./luna install` for a full installation or `./luna install --desktop-only` for the desktop alone. Use the same command to rebuild after upgrading Hyprland.
4. Press Super to open Start. Run `omarchy-xp doctor` to check your installation.

## Diagnostics and recovery

Open **Omarchy XP Theme Settings → About and diagnostics** to see the version and read-only checks. Choose **Refresh** to run the checks again or **Copy results** to copy the report. The same checks are available in a terminal.

| Command | When to use it |
| --- | --- |
| `omarchy-xp doctor` | Check the installed components and session. |
| `omarchy-xp doctor --json` | Read the results from a script. |
| `omarchy-xp update --check` | Print the available upgrade or the installed version when up to date. |
| `omarchy-xp update` | Update to the default release. |
| `omarchy-xp update --version 1.6.0-rc.2` | Select a specific release. |
| `omarchy-xp rollback` | Return to the previous version when available. |
| `omarchy-xp uninstall` | Remove XP and restore the settings it managed. |

Use `omarchy-xp update --desktop-only` to skip boot changes on an update. If the installer reports interrupted boot changes, run the full `./luna install` from the source directory to recover.

Rollback checks the previous version’s file list and backups before making changes. If an older rebuild left an incomplete record or a backup is damaged, run `omarchy-xp doctor` to check the installation journal and the first backup. Keep `~/.local/state/omarchy/luna-install/` and restore any missing originals from a trusted backup before retrying.

If the command is missing, reopen the terminal and check that `~/.local/bin` is on `PATH`. For an older installation, run the installer from the source directory. If window borders or previews stop working after a Hyprland upgrade, match the development files to the running version and rebuild.

The installer keeps the original backup in `~/.local/state/omarchy/luna-install/` across upgrades. A failed upgrade restores the previous installation. After an interruption, rerun the install command to recover. If you installed 1.2.0 manually and an older installer recorded XP as your original theme, pass the actual previous theme directory name on the first upgrade, for example `./luna install --adopt-legacy vantablack`.

To uninstall from settings, press Ctrl+F, search for **uninstall** and confirm in the dialog. You can also run `./luna uninstall` from the source directory. With XP active, removal restores the original theme and wallpaper. If you switched away, your chosen theme stays active. Edited files stay in place, with conflicting originals saved under `~/.local/state/omarchy/luna-originals-*`. Desktop files, avatars and shortcuts are yours to keep. The installer checks optional packages for changes and other dependents before removing them.

## Start and taskbar

- Press either Super key or click Start. Type an app name, use the arrow keys to select a result and press Enter. Esc clears the query, then closes the menu. Tab and Shift+Tab cycle between menu sections. Use Page Up and Page Down for long lists.
- Click the portrait to choose a built-in avatar or browse for an image. The lock screen shares this portrait. Enter submits your password, Esc or Ctrl+U clears it. Switching themes restores Omarchy's lock screen.
- Hover over a workspace number to preview its windows, including minimized ones. Click the number to switch. Drag a task button horizontally to move its whole workspace group and reassign the occupied workspace numbers.
- Click an active task to minimize it and click again to restore. Right-click a task or title bar for window commands. Hovering leaves keyboard focus where it is.
- Click the arrow by the clock to expand the tray. Right-click to pin or hide icons. Hover over a notification to expand it.
- Right-click the desktop to create shortcuts. Toggle apps with Space and confirm the selection. Drag local files onto the desktop to copy them into `~/Desktop`. Press F2 to rename, Alt+Enter for properties or Shift+F10 for the context menu.

## Theme settings

![English theme settings with desktop options](media/settings-en.png)

Right-click the desktop and open **Omarchy XP Theme Settings**. Search with Ctrl+F, select a result with the arrow keys and press Enter. Ctrl+Tab and Ctrl+Shift+Tab move between pages. Most changes take effect immediately. A star marks an unsaved rule. Press Ctrl+S to save the current rule, or use Apply for Logitech changes.

- **Language**. Search for “language” and choose **Change language…** to change the entire Omarchy session. Luna supports English, Chinese (Simplified and Traditional), Hindi, Spanish, Arabic, French, Bengali, Portuguese, Indonesian and Urdu. Spanish locales share the Mexican Spanish translation. Brazilian Portuguese has a dedicated translation and other Portuguese locales use European Portuguese. Omarchy determines which regions appear in the picker. Missing strings fall back to English. Reopen My Computer and its tools to refresh translations. Folder names follow the filesystem.
- **Wallpaper**. Select a thumbnail on the desktop page or press Super+Ctrl+W for Omarchy's picker. Toggle **Animate the wallpaper** to control motion. On battery, the default switches to a still image at 30% or below. Adjust the threshold or select a fixed battery mode. Locking the screen or covering the workspace with tiled, maximized or full-screen windows pauses rendering.
- **Icons**. Set rows, columns, size and sort order. Grid snapping allows gaps. Auto-arrange fills them. Shift-click a range or Ctrl-click individual icons, then drag the group. Esc cancels the drag.
- **Sound and appearance**. Preview desktop event sounds in settings. Volume follows the system. Switching themes restores the previous cursor and icon settings. See the [terminal palette](../alextjy.luna/terminal/preview.png) and [cursor set](../alextjy.luna/Omarchy-XP/preview.png).
- **Input**. In **Touch and input**, enable automatic switching to associate input sources with applications. Super+I cycles sources. Click the taskbar language button to move forward or right-click to go back. Fcitx5 users can also use the [Smart ABC skin](../alextjy.luna/fcitx5/preview.png).

### Edge shelf

Rest the pointer on the top edge for 350 ms or drag a file or text there to open the shelf immediately. The corners stay available for hot corners. In **Omarchy XP Theme Settings → Edge shelf**, choose an edge, set the delay and select or reorder the panels. Side edges and narrow screens use tabs. Drag over a tab to choose a destination.

Choose **Keep open** while working across apps. After editing, press **Esc** or click the close button to put the shelf away. Run `omarchy-shell alextjy.luna shelf` to toggle it on the current screen.

The default storage folder is `~/Documents/Luna Shelf`. Type a path, browse or drop a folder into the path field, then choose **Apply**. Changing folders loads the new location. Existing files stay where you saved them, including when you switch themes or uninstall.

| Panel | How to use it | Storage |
| --- | --- | --- |
| Notebooks | Click **+** to start a notebook or the magnifying glass to find one by title. Dropped text goes at the end. | Each notebook has a Markdown file in `Notes/`. Its name starts with the title and ends with an ID to distinguish duplicate titles. |
| To-do lists | Press Enter to add another task. Drop multiple lines to add several tasks at once. | Each list has a Markdown file in `Tasks/` with `- [ ]` and `- [x]` checkboxes. |
| Clipboard | Click to copy. Star an entry to save it. Use the star in the header to show saved clips. | `Clipboard/` holds saved clips and dropped text. History comes from Omarchy, with the current clipboard text available when the history service is off. |
| Temporary files | Drop local files or folders to keep copies. Drag them into apps or open the folder from the header. | `Files/` keeps copies until you remove them. Duplicate names get a number. Dropped text becomes a text file. |

Notebooks and lists save as you type. Closing the shelf or switching documents submits pending edits immediately. If a file changed in another app, the shelf saves your edits in a separate file. If saving fails, fix the folder and click **Retry** while the shell is running.

### Theme releases

Under **Updates and cables**, select **Check now**. When a newer release appears, choose **Install update**. The installer checks that the offer is still current. Updates restart Omarchy Shell and preserve the installed desktop or full scope. Stable installations stay on the stable channel.

Scheduled checks and automatic installation are off by default. Set the interval between 15 minutes and 7 days to check GitHub Releases while XP is active and unlocked. You can opt into automatic installation separately. If the update requires a password, start it manually. The software package check below has its own schedule.

### Calendar subscriptions

Click the clock to see lunar dates for 1900–2100, including leap months. Switch them off under **Calendar**. Search by name or region code to subscribe to Google holiday calendars for multiple countries and regions. The picker lists 250 regions. The panel identifies empty calendars from the provider.

Add one public `https://` or `webcal://` iCalendar feed from Apple Calendar, Google Calendar or another provider. Luna reads all-day events, multi-day events and common yearly recurrence rules. Hover over or tap a marked date for details. Opening the calendar refreshes stale feeds once a day. A failed refresh keeps cached events and allows another attempt after 15 minutes. Removing a custom subscription deletes its cache and its private URL file at `~/.config/omarchy/luna-calendar.url`.

### Omarchy settings and plugins

Change workspace layout, gaps, corners, transparency, animations, night light, text size, icons, bar, clock, dock, notifications, power and default apps. The available settings depend on the installed Omarchy commands and hardware. Open native menus from this page for fonts, keyboard, region, network and security. These changes apply to your Omarchy session.

Under **Omarchy plugins**, search by name, inspect sources and install from a Git HTTPS address. Enable, disable, update or remove a plugin after reviewing the prompt. Luna protects built-in components and its own plugins and checks local changes and repository ownership before updates and removal. Reloading plugins may close Settings.

### Fonts

Luna uses a 13 px base size and picks installed fonts for each script. The Latin preferences include SF Pro, Inter and Adwaita Sans. Chinese uses available Microsoft YaHei, JhengHei, PingFang, Noto Sans CJK or Source Han Sans fonts. The package ships the [family preferences](../alextjy.luna/fonts/families.json). Commercial fonts come from your system.

## Windows and gestures

Hover over the Luna maximize or restore button for half a second, right-click it or touch and hold to open the snap grid. Click a position or press a number on the keypad. Esc cancels. Under **Hot corners**, assign each corner an action such as opening Start, showing the desktop or switching workspaces. Set a dwell time between 150 and 1500 ms. All four actions start disabled.

Use **Touchpad** to set tracking and scrolling speeds, natural scrolling, tap to click, two-finger right-click, disable while typing, tap dragging and drag lock. On supported hardware, select three- or four-finger dragging. Reset the page to restore the system settings.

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

## Files and archives

Double-click **My Computer** for favorites and drives, or press Super+Shift+F for your home folder. Super+Alt+Shift+F opens the current terminal directory. Press F1 for shortcuts.

| Task | Controls |
| --- | --- |
| Navigate | Ctrl+L edits the path, Backspace goes up, Alt+Left goes back. F9 toggles the sidebar and Ctrl+H shows hidden files. |
| Manage tabs | Ctrl+T opens a tab, Ctrl+W closes it and Ctrl+Shift+T reopens the last closed tab. Middle-click a folder to open it in a tab. |
| Find files | Use / or Ctrl+K to filter by name, including patterns like `*.webp`. F3 or Ctrl+F searches names and contents. Esc stops a running search. |
| Preview | Space opens images, audio, video, PDF or text previews. Office previews extract text. Press Space or Esc to close. |
| Transfer | Drag with Ctrl to copy, Shift to move or Ctrl+Shift to create a shortcut. Ctrl+Shift+C copies paths. Esc cancels an operation and Ctrl+Z undoes recoverable changes. |
| Delete | Delete moves items to the Recycle Bin. Shift+Delete permanently deletes after confirmation. Clear filters before emptying the bin. |

Add a favorite and drag it in the sidebar to reorder it in Start. Each folder remembers its view. Right-click images to create compressed JPEG, WebP or PNG copies. Animated images use the first frame.

### Network drives and file chooser

Choose **Layout** for one pane, two to four columns or rows, or a 2 × 2 grid. Click a pane or use F6 and Shift+F6 to change focus. Drag between panes to move files or hold Ctrl to copy. Ctrl+Z undoes recoverable operations.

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

- Select files and right-click to create a ZIP, 7z or TAR archive. ZIP and 7z support AES-256. For split 7z archives, keep all parts together and open `.7z.001`. Double-click an archive to browse, test or extract it. Drag files into supported single-volume archives to add them.
- **DiskTree** maps disk usage. Double-click to descend, Backspace to go up and Space to mark items. Press C to review marked files before removal.
- **LocalSend** sends selected files to nearby devices or a manually entered IP and port. Review incoming files and the destination before accepting. XP can receive with all file windows closed. Discovery and transfers default to UDP and TCP port 53317.
- **Syncthing** opens the official panel served by the local user service. Use its own controls for devices, shares, versioning, connections, logs and advanced options. Starting from a folder can prefill its path. Enable the GUI on a loopback address. The embedded view requires Qt WebEngine Widgets at build time. You can also open the panel in a browser. **Mole** shows cleanup previews and history. Its own configuration controls cleanup scope. When an optional component is missing, review the installation prompt or decline to return to your files.

## Resource monitor

Hover over the readings at the right end of the taskbar for half a second to see CPU, memory, network totals and disk rates. Right-click to choose metrics or change the single-click action. To restore hidden readings, search settings for `btop`. Missing sensor data appears as `--`.

![Taskbar preview with sample readings](media/resource-preview-en.png)

Click the readings once to open **Resource Viewer** by default. Choose a device or a 1, 5 or 15 minute history. The viewer and taskbar share the selected network interface and sampling interval. Press Ctrl+F to find a process by name, PID or user. F5 or Pause freezes the viewer while the taskbar continues updating. Locking the screen stops sampling.

The graphs show averages and peaks. Hover to inspect individual samples. Utilization turns orange at 70% and red at 90%. Temperature thresholds are 80°C and 90°C. Process CPU figures are system-wide. Cell colors start at 50% and 90% of one core, 5% and 15% of physical memory or 10 and 100 MiB/s for disk I/O. Filter by owner or activity, inspect parent and child processes, or copy a command line. Terminating a process requires confirmation and permission.

Luna reads GPU counters when the taskbar shows a GPU metric, the hover preview is open or the viewer is updating. On Intel Xe and i915, it estimates the busiest engine from accessible DRM clients and discovers new clients every ten seconds. On NVIDIA hardware it can query the local `nvidia-smi` tool.

## Networks and devices

- **My Network Places** uses local Tailscale services. Press Ctrl+F to find a device, Ctrl+C to copy its address and F5 to refresh local status. Names follow the admin console once changes reach this client. Disconnect for a temporary break. Logging out invalidates the device key.
- **Broadband Connection** connects to a local Mihomo controller at `127.0.0.1:9090` by default. Match the loopback address and port to `external-controller` and enter the API secret if configured. The window keeps the secret for the current session. Double-click a node to switch new connections.
- Search settings for **Logitech** to check battery levels and change supported device settings through OpenLogi. [See the Logitech panel with sample device data](media/openlogi-en.png). Under **Updates and cables**, inspect current connections or configure cable notifications. Inspect USB 2/3/4, Thunderbolt, HDMI, DisplayPort, Ethernet and audio connections. Electronic markings, USB PD contracts, charger limits and link rates appear separately. A missing cable rating stays unknown when the hardware or kernel omits it.

## Packages and ClamAV

Open **Package Manager** from Start to search installed packages, inspect dependencies and review updates. Ctrl+F searches names and descriptions. Press Enter to search available packages with the same terms. The source list reflects installed tools and can include Pacman, AUR/local packages, mise, plugins, npm, uv and Flatpak.

Open **ClamAV** at the bottom of Start to check protection status and scan files. If missing, confirm the Pacman installation prompt to install it.

[Contributing](../CONTRIBUTING.md) · [Security reports](../SECURITY.md) · [Original artwork and implementation references](guide.md#来源) · [Third-party notices](../THIRD_PARTY.md)
