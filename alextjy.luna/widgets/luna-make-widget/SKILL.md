---
name: luna-make-widget
description: Create, preview, install, place, resize or revise Omarchy XP (Luna) desktop widgets from natural-language requests. Use for 桌面小组件, 桌面小工具, clocks, notes, weather, system metrics and dashboards combining HTTPS APIs with local apps or device readings.
---

# Luna desktop widgets

Use `omarchy-xp widget` in an installed session. In an Omarchy XP checkout use `./luna widget` with isolated HOME, XDG paths and TMPDIR inside the repository for development. Respect the requested target and installation scope. The commands below use the installed entry point.

## Pick the shortest path

- Inspect `omarchy-xp widget list`. The JSON contains catalog, settings, instances and skill status. Look up existing package IDs and instance keys before changing a layout. Keep the user's other instances and options.
- For a built-in, preview by ID and place directly. For a variation create a package in a fresh directory, edit its manifest and translations, validate it and render the actual result. Screenshots use sample weather and metrics, and the local calendar.
- For a new visual or interaction choose the custom template. Keep its editable source outside the managed theme and installed revision store. Use the existing Luna chrome, theme colors and sizing. Prefer a declarative package when it meets the request.

```bash
omarchy-xp widget create ./desk-load --template metrics
omarchy-xp widget validate ./desk-load
omarchy-xp widget preview ./desk-load --language zh-CN --output ./desk-load.png
omarchy-xp widget preview ./desk-load --style glass --size 206 136 --language en --output ./small.png
```

Open the PNGs, check clipping, alignment, contrast, missing data and the requested style. Correct any failures before publication. When the user asks for placement, install the package and place its ID. A built-in needs only the place command.

```bash
omarchy-xp widget install ./desk-load
omarchy-xp widget place local.desk-load --screen primary --anchor top-right
omarchy-xp widget list
```

Check the returned selected key and matching instance, the global enabled flag and per-instance hidden flag. When revising a package, reinstall the same ID to keep its instances. Use the previous revision if verification fails. With access to the requested desktop, check the visible result and ensure nearby icons remain usable.

## Build the custom example

Choose **Theme settings → Desktop widgets → Custom widgets** or use the commands below. The custom template creates a date and greeting card. Use a fresh folder with a lowercase name like `desk-card`. A dotted name supplies the exact package ID. Keep the `luna.` namespace for built-ins.

```bash
omarchy-xp widget create ./desk-card --template custom
omarchy-xp widget validate ./desk-card
omarchy-xp widget preview ./desk-card --size 144 108 --language zh-TW --output ./small.png
omarchy-xp widget preview ./desk-card --options '{"label":"Studio"}' --output ./card.png
omarchy-xp widget install ./desk-card
omarchy-xp widget place local.desk-card --key welcome
omarchy-xp widget set welcome '{"options":{"label":"Studio"}}'
```

Edit `Widget.qml` for layout and typography, `manifest.json` for defaults, and `i18n/{en,zh-CN,zh-TW}.json` for `name` and `greeting`. A string `options.label` in the manifest exposes a per-instance label in Settings, including for sandboxed views. Validate, preview and reinstall the source after edits. `reload` refreshes the installed copy. Restore a working revision with `rollback local.desk-card`. Keep previews outside the package.

## XP MCP and structured CLI

Read the schema with `list_capabilities({"name":"widget.preview"})` or `omarchy-xp capabilities widget.preview`. Use `run_action` with `{"action":"widget.create","arguments":{"directory":"/absolute/path/desk-card","template":"custom"}}` or pass the same argument object to `omarchy-xp run widget.create`. Development works offline. A detected session must be unlocked.

- With `files`, use `widget.create` with `directory`, then `widget.validate` and `widget.preview` with `target` (absolute path or ID). Preview returns a PNG data URL in `image`. Both return declared `feeds`. Use `samples` for an absolute JSON file path.
- With `files` and `desktop`, use `widget.install` with `directory` and the reviewed preview's `digest` as `expected`. Then call `widget.place` with the returned `installedId` as `id`. Read `widget.list` before editing. Use `widget.set` with `key` and `changes`, such as `{"options":{"label":"Studio"}}`. Use `widget.settings` for global changes. `widget.uninstall` requires `id` and `confirm: true`.
- Add `network` to use `allowFeeds: true`, `widget.data` or `widget.frame`. Reviewed in-process installation with `trust: true` requires `network`, `lifecycle` and `confirm: true`. Use it only with explicit permission. `widget.skill` requires `desktop`, `files` and `agent`.

## Commands and state

- Templates are `analog-clock`, `digital-clock`, `calendar`, `weather`, `metrics`, `note`, `music`, `countdown` and `custom`. Built-in IDs start with `luna.` and match template names except `luna.system-monitor` for metrics.
- Use `place ID --screen primary --anchor top-right` with top-left, bottom-left, bottom-right or center as alternatives. An output name pins to that display. Optional flags include `--position X Y`, `--size W H`, `--options JSON` and a stable `--key KEY`. Read the list before retrying a placement with a given key. Positions are logical pixels. Snapping and icon avoidance can adjust the final rectangle.
- `set KEY '{"style":"glass","anchor":"bottom-right","position":null,"options":{"label":"Studio"}}'` patches one instance. Other fields include size, screen, hidden, locked, network, localData and opacity (30–100). Pass JSON on stdin with `set KEY -` for multiline text. Styles are classic, glass and minimal. `settings JSON` patches global enabled, locked, snap, avoidIcons, powerSave, network, localData, style or opacity.
- `duplicate KEY` copies an instance. `remove KEY` removes that instance and its data. `reload ID` reloads placed instances. `rollback ID` swaps two intact revisions. Reinstalling a broken package preserves the previous revision. Rolling back a broken package restores that revision and leaves local edits on disk. `uninstall ID` removes a package and all its instances. Keep removal scoped to the user's request.
- Clock options include seconds, twelveHour and offset (minutes east of UTC, null for local). Calendar accepts lunar and a holidays object keyed by YYYY-MM-DD. Set weather city and fahrenheit only as requested. Weather sends that city to Open-Meteo when online. Notes use text. Countdown accepts label and minutes. To start it set deadline to the absolute Unix time in milliseconds. Reset with deadline 0 and remaining in seconds.

## Package API v1

The scaffold creates manifest.json with a stable lowercase dotted ID, apiVersion 1, name, version, defaultSize and minimumSize. Optional fields include style, options, allowMultiple and resizable. Keep English, zh-CN and zh-TW catalogs in i18n/ with the same keys. Preserve the user's content during translation.

Metrics use an items array such as `[{"source":"system.cpu","display":"line-chart"},{"source":"system.memory","display":"progress-bar"}]`. Sources include cpu, memory, disk, swap, gpu, temperature, upload, download, read and write under system. Use value or line-chart for rates, progress-bar for percentages. The default onClick opens the resource viewer.

For custom widgets, edit Widget.qml and retain the root Item with `required property var api`. Use QtQuick imports and package-relative files. The host supplies the title and outer frame. Bind dimensions to the parent. Use plain Text with textFormat Text.PlainText, api.fontFamily, api.dp(n), api.ink and api.accent. Read api.t(key), api.locale, api.title, api.options, api.now, api.active, api.preview and api.payload. Keep animations and timers conditional on api.active. Use api.save({key: value}) to persist instance options and api.action("settings") or api.action("openResourceViewer") for desktop actions.

The custom template includes `import "Luna"` with WidgetText and WidgetButton. Bind each control's api property to the root api. A trusted package may add Settings.qml at its root. Use a sized Item or Column with required property var api, and api.options, api.save(changes), api.language, api.t(key), api.fontFamily, api.ink, api.accent and api.dp(n). The desktop shows it when the instance is selected in Settings.

Custom QML defaults to an isolated static view refreshed by the host. For live interactions, review all QML, imports and helpers first. Use `install DIR --trust` only with trusted code and the user's authorization for in-process execution. This grants shell privileges. Trusted views can use api.reading.history with system data and the nullable MPRIS api.player for controls with media data.

## Combine local and online data

For a dashboard create a custom package and add only the needed declarations to manifest.json. This example pairs a public GitHub repository with CPU, network and a local app's queue.

```json
{
  "sources": ["system", "network"],
  "feeds": {"repo": "https://api.github.com/repos/omacom/omarchy"},
  "localFiles": ["queue"],
  "interval": 900,
  "localInterval": 15
}
```

Bind to the named entries on `api.sources` in Widget.qml. The first frame, idle hardware or an offline API can have missing values. Keep each reading independent and show a fallback. Treat external strings as plain text.

```qml
readonly property var cpu: api.sources.system?.value?.cpu
readonly property var stars: api.sources.repo?.value?.stargazers_count
readonly property var jobs: api.sources.queue?.value?.pending
readonly property var upload: api.sources.network?.value?.upload
```

| Source | Fields in value |
| --- | --- |
| system | cpu, memory, swap, disk (busy percent), memoryUsed and memoryTotal (bytes), temperature (°C), read and write (bytes/s) |
| gpu | gpu (percent), gpuTemperature (°C) |
| network | adapter, upload and download (bytes/s), sent and received (bytes) |
| battery | percentage (0–100), onBattery, timeToEmpty and timeToFull (seconds) |
| media | identity, trackTitle, trackArtist, isPlaying |
| updates | count, checkedAt (Unix milliseconds) from the last Luna update check |

- Each feed is a fixed public HTTPS GET returning JSON. Use a direct URL without credentials or redirects. The host shares cached responses by URL. Set interval to 60–86400 seconds, default 900. A single legacy `feed` maps to `api.sources.feed` and, without a provider, `api.payload`.
- Each local file name maps to `~/.local/share/omarchy-xp/widget-data/NAME.json` under the user's home. Use a cooperating app's exported JSON. Use atomic replacement when publishing an export. For private services have the app export just the display fields. Keep secrets out of manifests, files, options and screenshots.
- Use up to four feeds and four files, each at most 64 KiB. Choose unique names matching `[a-z][a-zA-Z0-9_]{0,31}` distinct from built-in source names, feed and JavaScript object methods. Set localInterval to 5–86400 seconds for file reads and local snapshots in isolated views or providers, default 15. Trusted views receive live component updates. The shell pauses hidden widgets and can slow polling on battery.
- Check `value`, `updated` (Unix seconds for feeds and files), `error`, `stale`, `offline`, `unavailable` and `disabled`. Last good feed data can accompany stale or offline. Global network controls online refresh. Per-instance network can also hide cached data. Global and per-instance localData control component snapshots and exported JSON.

For calculations add `"provider":"provider.py","providerInput":"sources"` to the manifest. The sandboxed Python 3 helper reads a single JSON object from stdin and prints one JSON object for api.payload (64 KiB, 6 seconds). It has the package, standard library and temporary storage. The host handles network and desktop access. Omitting providerInput preserves the original options-only input.

```python
import json
import sys

request = json.load(sys.stdin)
sources = request["sources"]
repo = sources["repo"].get("value") or {}
system = sources["system"].get("value") or {}
print(json.dumps({"stars": repo.get("stargazers_count"), "cpu": system.get("cpu")}))
```

Validate and preview offline. Use a separate samples.json containing raw named values such as `{"repo":{"stargazers_count":42},"queue":{"pending":2},"system":{"cpu":0}}`. Local components have sample defaults. A null sample simulates an unavailable source. Verify both populated and missing states. For a requested online widget, review the exact URLs and use `--allow-feeds` to let the host retrieve them while the view stays isolated.

```bash
omarchy-xp widget validate ./desk-status
omarchy-xp widget preview ./desk-status --samples ./samples.json --output ./online.png
omarchy-xp widget preview ./desk-status --output ./offline.png
omarchy-xp widget install ./desk-status --allow-feeds
omarchy-xp widget place local.desk-status --anchor top-right
```

Inspect the placed instance on the desktop for live readings. To exercise the same provider from the CLI, `data KEY --snapshot '{"system":{"cpu":30}}'` supplies simulated component readings and returns sources and payload. This command uses the instance’s actual feed and file settings.
