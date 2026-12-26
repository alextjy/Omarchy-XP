---
name: omarchy-xp
description: "Discover, inspect and automate Omarchy XP (Luna) settings and built-in desktop operations via the omarchy-xp CLI or local MCP. Use for theme preferences, snapshots, window and input rules, files, devices, networks, security and maintenance, including headless hosts. 用于无头读取和配置 XP 主题、桌面与内置工具，按需联动图形界面。"
---

# Omarchy XP

已安装时使用 `omarchy-xp`。在源码目录开发时使用 `./luna`。两个入口和 MCP 共享操作名、参数、校验和错误码。按本次安装实际返回的能力工作。

适配或验收 Cua 和 computer-use-linux 前，核对 trycua/cua 最新的 `cua-driver-rs-vX.Y.Z` 和 agent-sh/computer-use-linux 最新正式版。Cua 仓库将三段数字的正式版也标为 Pre-release。校验官方 Linux 包的 SHA-256，显式指定 `--driver` 和 `--linux`，核实实际路径、`--status`、MCP 初始化版本与工具清单。旧版仅用于兼容回归。独立验收时逐端重连，在同一连接执行动作并读回。Linux 的绝对坐标通道看 `linux_pointer_routes`。允许前台开窗时，Cua 新建临时网页任务可用 `browser_prepare` 的 `isolated_new`。需保持焦点时使用 XP 访客窗口并核实授权。

## 发现和选择入口

1. 先用 `omarchy-xp status` 或 MCP `get_status` 查看版本、桌面连接和原生文件工具。用 `capabilities` 或 `list_capabilities` 查看当前授权。一次任务选一个入口写入。
2. 用 `omarchy-xp capabilities files.search` 或 `list_capabilities({"name":"files.search"})` 查询参数、所需权限、是否需要会话和后台支持。CLI 通用语法为 `omarchy-xp run 操作名 'JSON对象'`，也可把最后一个参数写成 `-` 从标准输入读取。MCP 通用语法为 `run_action({"action":"files.search","arguments":{"path":"/absolute/directory","pattern":"*.txt"}})`。路径用绝对路径。
3. 先读取当前值和选项。主题配置用 `config list`、`config get windows` 或 `get_theme_settings({"key":"windows"})`。按返回的类型、范围、候选值、示例和 writable 填写。系统设置用 `system list` 或 `get_omarchy_settings`。离线读取时检查 available 和 reason，写入系统设置需要已解锁的 Omarchy 会话。涉及软件包、外发、永久删除或系统维护时，确认用户指定的对象和范围。只在已授权时传 `confirm: true`。
4. 仅在需要辨认实际画面、操作应用控件、验证焦点或截图时使用 `omarchy-xp-computer-use` Skill。按窗口 PID、标题和工作区重新匹配 Cua 与 computer-use-linux 的窗口标识。配置写入用本 Skill 读回，避免通过两个连接重复操作。

## 变更和恢复

```sh
omarchy-xp config get windows.gap
omarchy-xp config set windows.gap 8 --expected 0 --dry-run
omarchy-xp config set windows.gap 8 --expected 0
omarchy-xp config get windows.gap
```

按读取到的 JSON 类型传入 `expected`，区分布尔值和数字。核对能力清单中的 `scopes` 和 `conditionalScopes`。例如 `mole.run` 的 `command` 为 `uninstall` 时，需要同时授权 `files` 和 `packages`。

将示例的 0 换成读取到的当前值。批量变更前可用 `snapshot create before-layout` 保存主题偏好，选择未使用的名字。用 `config apply - --dry-run` 输入 JSON，如 `{"windows":{"gap":8},"resources.interval":2000}`。核对返回的所有联动项后去掉 `--dry-run`。用 `snapshot diff before-layout` 检查回退影响，确需回退才执行 `snapshot restore before-layout`。快照范围为主题偏好。图标位置、触控规则和自定义启动项需要相应授权。

MCP 可用 `set_theme_setting({"key":"windows.gap","value":8,"expected":0,"preview":true})` 或 `apply_config({"changes":{"windows.gap":8},"expected":{"windows.gap":0},"preview":true})`。核对后以相同条件提交并读回。用 `reset_config` 重置指定键、组或 `all`。`windows` 重置与窗口管理页一致，保留触控页的 holdTime 和 turnAngle。完整数组会替换原数组，编辑规则时保留无关项。

## 按目标选择操作

- 在已解锁的 XP 会话用 `omarchy-xp desktop settings` 打开或激活主题设置。MCP 需要 `desktop` 权限，用 `run_action({"action":"desktop.settings","arguments":{"page":"resourceTab"}})` 跳到资源监控。省略 page 返回当前页，用 `capabilities desktop.settings` 查可选值。切换窗口保留草稿。关闭时用 `windows.list` 核对标题、id 和 pid 后调用 `windows.action` 的 `close`，有草稿时由用户确认。
- 桌面图标用 `desktop.icons` 获取 key 和格位，用 `desktop.open` 打开。刷新桌面用 `desktop.refresh`，需要 desktop 权限和已解锁的 XP 会话。先查 `shortcuts.list`，将 ids 作为 expected 交给 `shortcuts.edit`。撤销移除时把最新 ids 作为 expected，连同 removed 传给 `shortcuts.undo`。用 `tray.drawer` 和 `tray.set` 控制托盘，用 `desktop.action` 调用音量、亮度和媒体动作。
- 自定义桌面小组件先用 `widget.create` 在新目录生成 `custom` 示例，编辑 `Widget.qml`、`manifest.json` 和三语词典。`widget.validate`、`widget.preview` 的 `target` 是绝对路径或组件 ID，预览返回 PNG 数据 URL。这三项需要 `files`。管理实例另需 `desktop`。向 `widget.install` 传 `directory`，将返回的 `installedId` 作为 `id` 交给 `widget.place`。用 `widget.list` 查实例键，`widget.set` 传 `key` 和 `changes`。重新安装同一 ID 可更新已有实例。默认隔离运行，按 `conditionalScopes` 核对联网和进程内执行授权。详见 `luna-make-widget` 技能。
- 窗口用 `windows.list` 取 id 和 pid，核对后调用 `windows.action`。切换窗口用 `focus`。同一工作区的多个窗口可以同时保持最大化。`maximize` 和 `restore` 只改变目标窗口。回读时 `fullscreen` 为 1 表示最大化，2 表示全屏。吸附可传 grid，`middle` 需要三列。工作区操作用 `workspaces.action`。
- 用 `resources.snapshot` 即时采样，用 `resources.processes` 独立查询分组、排序和筛选后的进程。`resources.history` 读取已有采样，所有界面隐藏时历史可能有间断。`resources.pause` 冻结或恢复已打开的查看器及其历史。
- 用 `files.open` 打开目录时可指定临时 `layout`，取 `list`、`tiles`、`columns` 或 `split`，与 `app` 互斥。分屏用 `panes`（2–64）和 `perRow`（1 到窗格数），两项默认 2。四宫格用 `{"layout":"split","panes":4,"perRow":2}`，加绝对路径 `path`。需要 desktop、files 和已解锁的 XP 会话。
- 目录设置先查 `files.settings`。关闭 rememberViews 时写入 view 会影响全部目录。用 `files.preview` 或 `archive.preview` 读取预览，PDF 从第 1 页开始，音视频按 nextOffset 续读。用 `files.compressImages` 在原图旁生成多份压缩副本。粘贴前从 `clipboard.list` 读取 items 和 mode 作为 expected 和 mode。
- 划词工具栏用 `config get selection` 或 `get_theme_settings({"key":"selection"})` 读取偏好，需要 `rules`。用户指定的可信程序放在配置目录 `omarchy/luna-actions` 下。将文件名加入 `selection.local`，获准启用后把 `local:文件名` 加入 `selection.items`，保留两数组的其他项。当前选区用 `selection.show` 唤出，`selection.list` 取可用 ID 和 revision，`selection.dismiss` 传 revision 收起。三者需要已解锁的 XP 会话、desktop 和 rules。仅在用户明确要求执行时才向 `selection.invoke` 传 id、revision 和 `confirm: true`，另需 files，链接、邮件和网页操作还需 transfer。选文由工具栏经标准输入传给程序，成功时输出复制到剪贴板。冲突时重新读取，超时先核对结果。
- 查看随手栏剪贴板来源用 `clipboard.sources`，需要已解锁的 XP 会话、随手栏剪贴板、Omarchy 历史以及 desktop 和 files 权限。index 按 Omarchy 历史从新到旧从 0 起算，仅对当前结果有效。source 为 inferred 时将 app 表述为推测来源，unknown 时保留未知。
- 永久删除或替换文件前核对 `files.properties` 的 identity。清空回收站先读取无筛选的 `trash.list`，核对项目后原样提交 expected 和 `confirm: true` 给 `trash.empty`。发现冲突后重新核对。可逆操作返回的 undo 数组可作为 `files.undo` 的 steps。
- 软件包窗口有命令运行时，在已解锁的 XP 会话用 `packages` 权限调用 `packages.terminal`。核对提示后用 `packages.input` 提交返回的 revision、text（如 `"y\r"`）和 confirm=true。版本冲突时重新核对提示，密码交给用户在窗口输入。
- 用 `packages.updates` 传 `{"details":true}` 读取各来源的 name、source、version、available 及可用的仓库、大小、说明和网址。可传 source 和 filter，检查各组 error。省略 details 时 items 为三列数组。多选使用 `packages.batch`，每个 target 包含 source、name 和可选 version。先用 `packages.list` 核对安装版本，Flatpak 的更新详情可能显示提交号，安装版本见 installedVersion。
- 网络设置查询 `mihomo.settings`、`tailscale.settings`，再查对应 configure 的参数结构。通过 `tailscale.help` 发现本机命令，执行 `tailscale.tool` 需要 network、tailscale-tools 和明确确认。
- 搜索设备或用户用 `tailscale.status` 的 filter，state 可选 all、online、offline、exit。Mihomo 的 groups、connections、rules、providers 支持 filter。调用 `mihomo.rule` 时使用返回的原始 index，将对应记录作为 expected。用 `clamav.history` 的 view 查询 pending、quarantine 或 handled。用户要求重置扫描选项时调用 `clamav.reset`。
- Android 版 Omarchy XP 的随行锁、随手栏和远程桌面共用 `omarchyxp.apk`，包名 `io.github.alextjy.omarchyxp`。从 1.7 及更早版本迁移时，先导出随手栏数据，用新版导入并重新绑定随行锁。电脑设置页为「Android 手机」，操作标识 `nearbyTab`。远程桌面和随手栏剪贴板各自通过 Tailscale 授权。
- 在已解锁的 XP 会话用 `remote.list` 读 `windows` 和桌面快捷方式 `apps`，按当次 `id` 调用 `remote.focus` 或 `remote.launch`，需要 desktop、files。目标过期先刷新。其余远程操作另需 network、devices、security、transfer。明确允许手机遥控后才传 confirm=true 调用 `remote.start`。支持 `tailscale0` 与用户态网络，`starting` 表示正在检查连接。`waiting` 时仅向配对用户显示两分钟内有效的 Tailscale 地址 address 和配对码 code。用 `remote.status` 读 state、peer、viewing、frame，`remote.stop` 撤销授权。
- 手机已连接时用 `remote.view` 传 enabled 开关画面。操作前核对目标及当前 frame，切换显示器后重新读取。向 `remote.pointer` 传 frame、整数 x 和 y（左上 0，右下 10000）、kind（tap、right、press、move、release、up、down）。向 `remote.type` 传 frame 与 text（最多 512 个 UTF-16 单元）或 key（Return、BackSpace、Escape、Tab）。手机离开前台暂停，五分钟内可恢复。电脑锁屏结束授权。
- Android 随行锁需要已解锁的 XP 会话和 devices、security。用 `nearby.pair` 开始，两分钟内读取 `nearby.status`。请用户在手机上核对 display 的四组指纹，获得确认后将当次完整 candidate 作为 fingerprint 传给 `nearby.trust`。候选变化或过期要重新核对。`nearby.mode` 支持 off、lid、lock、touch、auto，`nearby.forget` 解绑。这三项写入都要明确确认并传 confirm=true。关闭模式用 `nearby.preview` 限时测量，`nearby.cancel` 结束预览或配对。`nearby.calibrate` 使用当前信号，`nearby.threshold` 接受 near（−85 至 −35），`nearby.adjust` 接受 delta（±3）。
- 通过 Tailscale 同步手机剪贴板需要 desktop、network、devices、files、transfer，已解锁的 XP 会话、随手栏剪贴板和 Omarchy 历史。用 `phoneShelf.clipboardStatus` 查 phase。用户要求开启时调用 `phoneShelf.syncClipboard` 传 enabled=true，提示用户在手机随手栏的剪贴板页输入 pairing.address 和一次性 pairing.code，两分钟内完成，配对码仅用于本次配对。connected 后只同步新复制的纯文本，最多 128 KiB。退出手机随手栏或锁屏即断开，传 enabled=false 主动停止。
- 管理手机随手栏条目需要 devices、files、transfer 和已授权的 adb。手机解锁并打开随手栏，多设备用 `ANDROID_SERIAL` 指定。按用户指定的 kind（notes、tasks、files、clipboard、favorites）调用 `phoneShelf.list`，可传 search。用原样的 kind、name、version 调用 `phoneShelf.read`、`phoneShelf.copy`（写入手机剪贴板）、`phoneShelf.share`（打开手机分享面板）、`phoneShelf.favorite`（加 enabled）或 `phoneShelf.delete`（明确确认并传 confirm=true）。`phoneShelf.save` 传 kind、body，笔记和待办还需 title，编辑追加 name、version。`phoneShelf.import` 传 kind 和电脑绝对路径 path，`phoneShelf.export` 传条目标识与未占用的电脑绝对路径 path。传输或读取片段前核实用户指定的范围。
- 读取通知正文需要 desktop 和 notifications。用 `notifications.list` 取 id 和 revision。读取历史传 `{"history":true}`。执行 `notifications.activate` 另需 menu 和明确确认。ClamAV 扫描可传新文件路径 report。用 `clamav.analysis` 预览脱敏文本，得到发送授权后向 `clamav.askAgent` 提交原 evidence、以 prompt 为值的 expected 和 `confirm: true`，需要 security、transfer 和 agent。

## 状态和权限

- XP 登录后直接进入桌面。用 `lifecycle.doctor` 检查旧版开机画面记录。已解锁的会话中，`lifecycle.install` 和 `lifecycle.update` 需要 lifecycle 权限与 `confirm: true`，默认清理旧版受管开机文件并通过 sudo 重建镜像。需要暂缓清理时传 `desktopOnly: true`，对应 `--desktop-only`。若启动镜像操作中断，从源码目录运行 `./luna install` 恢复。
- `pending_session` 表示已保存，待 XP 会话加载。需要活动桌面的操作等待目标会话解锁。遇到 `locked`、`session`、`permission` 时说明缺少的会话或授权，尊重当前客户端范围。
- `conflict` 时重读并合并用户的新值。`timeout`、`save` 或操作中断后先核对实际状态。`version` 时重新查询能力，运行 `omarchy-xp doctor --json` 并报告失配接口。更新后重新连接 MCP。
- 开始菜单用 `menu.list` 查看可见项，沿 submenu 逐层传 parent。优先使用专用无头操作。需要运行用户指定的现有菜单命令时，核对 label、id、revision 与实际用途，向 `menu.activate` 传同一 parent、id、revision、`confirm: true`。激活需要 `desktop` 和 `menu` 两项权限，可以启动外部程序或执行电源操作。
- 耗时任务先检查 `background`。例如 `jobs.start` 参数为 `{"action":"files.usage","arguments":{"path":"/absolute/directory"}}`。用返回的 `id` 调用 `jobs.get`、`jobs.cancel` 或 `jobs.delete`。压缩包任务可用 `jobs.pause` 和 `jobs.resume`，等状态变为 paused 再报告已暂停。取消后检查终态及已完成的文件。
- 接收文件用 `jobs.start` 启动 `localsend.receive`，核对 progress 中的来源、文件和大小。将任务 id 和本次 offer 交给 `localsend.reject`，或在获准接收后连同 `confirm: true` 交给 `localsend.accept`，可在确认时另传已有目录 destination。
- 配置 MCP 时用 `omarchy-xp mcp --print-config` 生成只读入口。按用户授权追加 `--allow theme` 等范围，重复该参数可组合范围。需要图形协作且已有解锁的 XP 会话时，追加 `--with-computer-use`。保留已有客户端条目。私密值用受保护的输入传递，报告中省略密钥、口令和个人路径。
