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

The download script needs curl and Python 3.11 or later. For the default install, follow the [one-line instructions](../README.en.md#install). To inspect the installer before running it or select specific options, download the script in a terminal as your regular user.

```bash
curl -fsSLo install.sh https://raw.githubusercontent.com/alextjy/Omarchy-XP/main/install.sh
```

Review the file, then run it from that directory. This example installs the desktop and skips the boot image rebuild.

```bash
bash install.sh --version 1.6.0-rc.2 --desktop-only
```

| Option | Effect |
| --- | --- |
| `--version 1.6.0-rc.2` | Select a release by version, omitting the leading v. The default is pinned to this RC until the first stable release. |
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
| `omarchy-xp update` | Update to the default release. |
| `omarchy-xp update --version 1.6.0-rc.2` | Select a specific release. |
| `omarchy-xp rollback` | Return to the previous version when available. |
| `omarchy-xp uninstall` | Remove XP and restore the settings it managed. |

Use `omarchy-xp update --desktop-only` to skip boot changes on an update. If the installer reports interrupted boot changes, run the full `./luna install` from the source directory to recover.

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

- **Language**. Search for “language” and choose **Change language…** to change the entire Omarchy session. Luna supports English, Simplified Chinese and Traditional Chinese, with English as the fallback. Reopen My Computer and its tools to refresh translations. Folder names follow the filesystem.
- **Wallpaper**. Select a thumbnail on the desktop page or press Super+Ctrl+W for Omarchy's picker. Toggle **Animate the wallpaper** to control motion. On battery, the default switches to a still image at 30% or below. Adjust the threshold or select a fixed battery mode. Locking the screen or covering the workspace with tiled, maximized or full-screen windows pauses rendering.
- **Icons**. Set rows, columns, size and sort order. Grid snapping allows gaps. Auto-arrange fills them. Shift-click a range or Ctrl-click individual icons, then drag the group. Esc cancels the drag.
- **Sound and appearance**. Preview desktop event sounds in settings. Volume follows the system. Switching themes restores the previous cursor and icon settings. See the [terminal palette](../alextjy.luna/terminal/preview.png) and [cursor set](../alextjy.luna/Omarchy-XP/preview.png).
- **Input**. In **Touch and input**, enable automatic switching to associate input sources with applications. Super+I cycles sources. Click the taskbar language button to move forward or right-click to go back. Fcitx5 users can also use the [Smart ABC skin](../alextjy.luna/fcitx5/preview.png).

## Windows and gestures

Hold Super and press Tab to open Exposé. Press Tab again to advance, use Left or Right to preview another workspace and release Super to switch. Esc cancels. Page Up and Page Down move through crowded pages.

Drag a title bar until the pointer meets an edge. The shaded area shows the result. By default, the top maximizes, the sides take half a screen and corners take a quarter. Move away or press Esc to cancel. Drag a shared border to resize adjacent windows together.

Right-click the title bar and press P, then select a position using the number pad layout. For example, 7 selects the upper left and 5 centers the window. For Move and Size, use arrow keys for eight-pixel steps, hold Shift for single pixels and press Enter to confirm. On a touchscreen, long-press the title bar for the same menu.

| Two-finger gesture area | Swipe horizontally | Swipe up or down | Pinch or spread |
| --- | --- | --- | --- |
| Luna title bar | Snap left or right | Maximize or minimize | Close or toggle full screen |
| Task button | Cycle windows of the same app | Activate or minimize | Close the app's windows or launch another instance |
| Empty taskbar | Cycle workspace windows | Restore or minimize workspace windows | Pinch to restore snapped windows |

Slide back to the starting point, pause for 800 ms or press Esc to cancel. Configure these actions under window management. For custom gestures, open **Touch and input**, choose a gesture, optionally specify an app and save the rule. App-specific rules take priority. Ctrl+Z restores the last deleted rule.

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

### Encryption and Privacy

Click **Encryption and Privacy** on the toolbar, choose **Tools → Encryption and Privacy → Encryption Control Panel**, or run `luna-files --privacy`. The panel shows which tools are ready. Right-click a selection on the desktop or in My Computer to act on it directly from **Encryption and Privacy**.

Luna uses existing installations first. On first use, confirm installation of a missing component to continue. Pacman provides age and VeraCrypt. Luna downloads Cryptomator CLI and Desktop separately from the official releases, checks each download and installs it for the current user. Encryption and copy operations keep the originals.

#### Files (age)

- **Encrypt** one or more files with a passphrase, recipient public keys, identity files or plugins. SSH keys, post-quantum protection and ASCII armor are available. Encrypt files individually or combine files and folders into an encrypted TAR archive.
- **Decrypt** by double-clicking a `.age` or `.age.txt` file and choosing the output path. Leave the identities list empty for a passphrase or add the matching identities or plugins. Double-click a decrypted TAR file to browse or extract it.
- **Keys** in the control panel (`luna-files --age`) generates classic and post-quantum identities, supports passphrase protection and exports public keys. **Inspect** reads the header and estimated sizes with `age-inspect`. Plugins must be available on your system.

#### Vaults (Cryptomator)

- **Create or add** by right-clicking files and choosing **Vaults (Cryptomator) → Add to new vault…** or **Add to existing vault…**. Enter a new folder path and password for a new vault. Adding files requires a writable FUSE mount. For an empty vault choose **File → New → Cryptomator vault…**.
- **Unlock** by double-clicking a vault folder, `vault.cryptomator` or `masterkey.cryptomator`. Copy files out of the mount to save decrypted copies. To browse the encrypted directory, right-click it and open it in a new tab. Vaults stay unlocked after closing the file window. Open the control panel (`luna-files --cryptomator`), select a vault and click **Lock**. If the mount is busy, close open files and retry.
- **Mount options** include a custom FUSE mount point, read-only access, disabling execution, GIO and local WebDAV. The native panel works with format 8 vaults protected by a local password. Use **Cryptomator Desktop…** to manage passwords, recovery keys and other vault types. Lock vaults opened by Desktop in that application.

#### Volumes (VeraCrypt)

Open **Encryption and Privacy → Volumes (VeraCrypt) → VeraCrypt Control Panel** or run `luna-files --veracrypt`.

- **Open a volume** by double-clicking a `.hc`, `.veracrypt`, `.vc` or `.tc` file in My Computer or on the desktop. For other names, including files without extensions, right-click and choose **Volumes (VeraCrypt) → Mount and open with VeraCrypt…**. The installed version determines format support.
- **Create a volume** by selecting files and folders, then right-clicking and choosing **Volumes (VeraCrypt) → Add to new encrypted volume…**. Check the path, suggested capacity, encryption algorithm, key derivation and file system. Follow VeraCrypt’s prompts to set a password and unlock the new volume. For an empty volume, choose **File → New → VeraCrypt volume…**.
- **Add to an existing volume** with **Volumes (VeraCrypt) → Add to existing encrypted volume…**. Select a mounted volume and click **Add here**, or select a container or device and click **Mount and add**. Both workflows copy items to the root of the volume and keep originals in place. Keep both copies or skip a name conflict. Press Ctrl+Z while the volume is mounted to undo the copy.
- **Manage mounts** in the control panel. Choose a slot or read-only access before mounting. Use **Mount options** to specify an empty mount folder, use the backup header or change kernel driver options. Set PIM, keyfiles and hidden volume protection in VeraCrypt. Check free space and properties, close files in use, then click **Dismount** or confirm **Dismount all**.
- **Volumes** and **Tools** provide device and favorite mounting, password, PIM and keyfile changes, header backup and recovery, keyfile generation, security tokens and self-tests. Choose **Open VeraCrypt…** for the official hidden volume and device wizards, favorites manager, benchmarks and preferences. Press F5 to refresh the panel afterwards.

### Archives and file tools

- Select files and right-click to create a ZIP, 7z or TAR archive. ZIP and 7z support AES-256. For split 7z archives, keep all parts together and open `.7z.001`. Double-click an archive to browse, test or extract it. Drag files into supported single-volume archives to add them.
- **DiskTree** maps disk usage. Double-click to descend, Backspace to go up and Space to mark items. Press C to review marked files before removal.
- **LocalSend** sends selected files to nearby devices or a manually entered IP and port. Review incoming files and the destination before accepting. XP can receive with all file windows closed. Discovery and transfers default to UDP and TCP port 53317.
- **Syncthing** manages folders and devices through the local user service. **Mole** shows cleanup previews and history. Its own configuration controls cleanup scope. When an optional component is missing, review the installation prompt or decline to return to your files.

## Resource monitor

Hover over the readings at the right end of the taskbar for details. Right-click to choose metrics or change the double-click action. To restore hidden readings, search settings for `btop`. Missing sensor data appears as `--`.

Double-click the readings to open **Resource Viewer** by default. Choose a device or a 1, 5 or 15 minute history. The viewer and taskbar share the selected network interface and sampling interval. Press Ctrl+F to find a process by name, PID or user. F5 or Pause freezes the viewer while the taskbar continues updating. Locking the screen stops sampling.

## Networks and devices

- **My Network Places** uses local Tailscale services. Press Ctrl+F to find a device, Ctrl+C to copy its address and F5 to refresh local status. Names follow the admin console once changes reach this client. Disconnect for a temporary break. Logging out invalidates the device key.
- **Broadband Connection** connects to a local Mihomo controller at `127.0.0.1:9090` by default. Match the loopback address and port to `external-controller` and enter the API secret if configured. The window keeps the secret for the current session. Double-click a node to switch new connections.
- Search settings for **Logitech** to check battery levels and change supported device settings through OpenLogi. [See the Logitech panel with sample device data](media/openlogi-en.png). Under **Updates and cables**, inspect current connections or configure cable notifications.

## Packages and ClamAV

Open **Package Manager** from Start to search installed packages, inspect dependencies and review updates. Ctrl+F searches names and descriptions. Press Enter to search available packages with the same terms. The source list reflects installed tools and can include Pacman, AUR/local packages, mise, plugins, npm, uv and Flatpak.

Open **ClamAV** at the bottom of Start to check protection status and scan files. If missing, confirm the Pacman installation prompt to install it.

[Contributing](../CONTRIBUTING.md) · [Security reports](../SECURITY.md) · [Original artwork and implementation references](guide.md#来源) · [Third-party notices](../THIRD_PARTY.md)
