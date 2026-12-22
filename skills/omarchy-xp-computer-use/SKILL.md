---
name: omarchy-xp-computer-use
description: "Operate desktop apps on Omarchy XP / Hyprland with Cua Driver and computer-use-linux MCP. Use for Cua Live views, Qt Widgets background keys, guarded action batches, GUI automation across workspaces, terminal or browser control, and verifying desktop actions. 适用于实时窗口操控、Qt 后台按键、跨工作区点击、中文输入、终端和网页协作。"
---

# Omarchy XP 双 MCP 桌面操作

直接使用客户端已连接的原版 MCP。优先用 Cua 完成可核实的窗口、控件和网页操作。需要按 TTY 定位、tmux 中文输入、网页方向键或补充核验时用 Linux。按实际工具清单识别连接，客户端可能给工具名加前缀。每次动作只交给一端。切换前结束当前批次，另一端重新读取目标。每条连接独立管理会话、控件引用和截图。

| 连接 | 识别与用途 |
| --- | --- |
| Cua（`cua`） | 列出 `list_windows`、`get_window_state`、`launch_app`。适合跨工作区、指定窗口、启动 XP 命令和精确浏览器操作。 |
| Live（可选的 `cua-live`） | 列出 `apps`、`computer`。适合当前可见窗口的连续操作。只列出 `computer` 时，遵守客户端锁定的进程范围。 |
| Linux（`computer-use-linux`） | 列出 `get_app_state`、`focused_window`。用于 AT-SPI、后台按键、tmux、DevTools 和独立核验。 |

适配、升级和验收前，核对 trycua/cua 最新的 `cua-driver-rs-vX.Y.Z` 和 agent-sh/computer-use-linux 最新正式版。Cua 仓库将三段数字的正式版也标为 Pre-release。校验官方 Linux 包的 SHA-256，显式指定 `--driver` 和 `--linux`，核实实际路径、`--status`、MCP 初始化版本与工具清单。旧版仅用于兼容回归。

## 确认环境与窗口

主题设置是独立窗口。按当前语言匹配「Omarchy XP 主题设置」「Omarchy XP 主題設定」或「Omarchy XP Theme Settings」，核对窗口内的搜索框和页签。切换应用后可回到原页，锁屏再解锁后重新读取窗口 ID。

1. 有本地命令权限时用 `omarchy-xp computer-use --status` 查看驱动版本、`cua_live_supported`、`cua_input_v3`、`cua_qt_keys` 和依赖。只有 MCP 时按可用清单调用 Cua `health_report` 和 Linux `doctor`。锁定、会话不明或 XP 已停用时暂停 XP 操作。
2. 在可用的 Cua、Linux 连接分别调用 `list_windows`，Live 调用 `apps({})`。用 PID、应用、标题和工作区交叉确认，区分同一进程的多个窗口。每端沿用自己返回的窗口 ID。同名窗口用窗口截图或控件内容消歧。打开对话框、重启应用或切换标签后重新匹配。
3. 后台任务先用可用的 Linux `focused_window`、Cua `get_cursor_position` 记录前台状态。有本地命令权限时，`omarchy-xp computer-use --windows` 一次给出焦点、各显示器当前工作区、逻辑工作区域、缩放和光标。对照动作前后状态，用户正在切换窗口时让出操作。
4. Linux `get_app_state` 传目标 `window_id`、`interactive_only: true`，只读控件时加 `include_screenshot: false`。Cua `get_window_state` 传目标 `pid` 与 `window_id`。用结果确认具体字段、按钮或终端提示符。

## 可见窗口的 Live 操作

1. 可运行本地命令时用 `omarchy-xp computer-use --windows --cua-live`。XP 将 Cua 的可见窗口与 Hyprland 按 PID 和窗口 ID 配对，返回 `cua_live_candidate`。普通 `--windows` 的 `on_active_workspace` 只表示工作区是否正在显示。用 Live `apps({})` 核实可选进程，传 `{"select":1234}`（替换为实际 PID）。目标在未显示的 `xp-agent` 或报 `no visible window` 时，直接用 Cua 独立工具，保留前台布局。实测 0.81.1 和 0.82.1 的 `--pid` 也要求窗口可见。
2. 调用 `computer({})`，核实返回的窗口和标题。多窗口时用这次返回的 ID 单独调用 `computer({"window":5678})`。从最新 `Current view` 读取编号、控件行和图片。严格后台任务须确认背景投递，XP 生成的 Live 连接默认使用后台模式。
3. 把已确认的连续操作放进一次 `computer` 调用，最多 12 步。下例假定第 0 行是要替换的主题字段，第 2 行是预览按钮，结果显示“预览完成”。按本次视图和应用语言替换参数。

```json
{
  "view": 7,
  "actions": [
    {"set": {"row": 0, "value": "会议记录"}},
    {"click": {"row": 2}},
    {"expect": "预览完成"}
  ],
  "wait_for": "change",
  "wait_ms": 1200
}
```

4. `set` 替换，`type` 指定控件插入，`insert` 在已确认的插入点输入，`point` 只取当前视图的图片坐标。用 `expect` 等待控件树中的文字，用 `wait_for` 等待画面变化（`change`）或窗口变化（`window`），`wait_ms` 最多 3000。遇到决策、提交或需要核实的动作就结束批次，核对新视图和实际应用结果。
5. 每个 `view` 只能提交一次。客户端暴露 `_meta["ai.cua/live"]` 时核对 `window`、`view`、`attempted`、`completed`、`unattempted` 和 `missing_receipt`。遇到 `sent`、缺失回执或批次中断，先读回应用结果。窗口移动、弹窗、切换目标、另一端写入或用户介入后重新观察。只补做确认缺失的步骤。
6. 若客户端支持资源订阅且列出了 `cua://live/preview`，可订阅并在更新通知后读取最新预览。预览和 `replay` 中的历史帧只供查看。Hyprland 返回 `sampled` 时画面按需采样。结束或交接时取消订阅并调用 `computer({"stop":true})`，释放观察和预览。

## 选择投递方式

| 目标 | 操作与验证 |
| --- | --- |
| Cua 控件 | `get_window_state` 加 `tree_format: "elements"`，用该窗口最新的 `element_token` 和可用的 `ui_tree_revision`。整字段替换用 `set_value`，插入用 `type_text`，都传 PID、窗口 ID 和 `delivery_mode: "background"`。核对 `value_readback` 或新树中的 `value`。若出现 `accessibility_window_identity_unproven`，先用窗口图或 Linux 重新确认目标，禁止从行号自行拼接令牌。 |
| Linux 控件 | `perform_action` 和 `set_value` 用最新 `snapshot_id`、`element_index`，省略 `delivery`。`action` 取控件实际列出的动作，先读勾选状态。整字段替换用 `set_value` 并检查 `verified`。插入时用 `type_text` 指定元素和 `delivery: "background"`。新树会替换上次快照。 |
| 后台鼠标 | 确认 Cua 输入通道可用并能定向该窗口。Cua `click`、`double_click`、`right_click`、`scroll`、`drag` 用目标 PID、窗口 ID 和 `delivery_mode: "background"`。点击优先用该端的 `element_token`，有 `ui_tree_revision` 时带上。按图点击用该窗口最新截图的局部坐标，支持时带一次性 `capture_id`。 |
| Qt 后台按键 | 按下文核对 XP 适配。Cua 独立工具用 `press_key` 或 `hotkey`，指定 PID、窗口 ID 和后台投递。Live 用当前视图的 `key` 或 `shortcut` 枚举。 |
| 读回 | `effect: "unverifiable"` 时先核对控件值、窗口截图、终端输出或网页 DOM，再决定下一步。Linux `include_tree` 会产生新快照。Cua 的 `session` 标识在同一任务内保持一致。 |

### Qt Widgets 后台按键

1. `cua_qt_keys.status` 为 `ready` 表示 XP 自己的测试窗口收到了后台按键。`--windows` 中 `xp_qt_listed: true` 表示当前可执行文件在 XP 管理的名单内。第三方应用按运行库匹配，每个应用仍要核实实际结果。刚启动或关闭对话框后，等窗口事件处理完成再刷新一次。仅有 MCP 时，先用 Cua 核实窗口和输入焦点，按当前任务需要执行操作。
2. 编辑字段优先按语义替换。确需移动插入点时，若目标文本为 `ABCD` 且插入点已在末尾，Live 当前视图可提交 `[{"key":"left"},{"insert":"X"},{"expect":"ABCXD"}]`。用新视图中的文本核实。隐藏窗口用独立工具 `run_steps`，依次传 `press_key` 的 `{"key":"left"}` 和 `type_text` 的 `{"text":"X"}`。中文优先用 `set_value` 并核对完整值。
3. XP「我的电脑」可用 `Ctrl+L` 定位地址栏、`Ctrl+K` 定位筛选框，`Alt+Left/Right/Up` 后退、前进、向上。核对地址栏值或筛选结果。窗口标题更新可能滞后，先等目标控件变化。第三方 Qt 应用可能接收普通按键却忽略窗口级快捷键。先核实目标字段，避免后续文本进入其他位置。
4. `client_drops_background_keys`、Qt Quick、窗口归属不清或 `failed`、`stale`、`paused` 时先找控件动作。确需按键且已确认前一步未生效时，Linux `press_key` 传 `window_id` 与 `delivery: "background"`，检查 `background.used`、`background.route` 和应用结果。`hyprland-send-key-state` 依赖 US 键位和应用内部焦点。
5. 用户要求启用时，先执行 `omarchy-xp cua --input auto`，再执行 `omarchy-xp cua --qt-keys auto`。限定 XP 文件管理器用 `--qt-keys xp`。自检失败时先核对版本、锁屏和会话，再用原模式重测。自定义驱动时各命令使用相同的 `--driver PATH`。用 `--qt-keys off` 撤销 XP 条目。让 XP 管理例外，禁止给用户应用发送试验按键。

### 批处理与读回

跨工作区连续操作优先用 Cua `run_steps`，指定 `pid`、`window_id`、`delivery_mode: "background"`、`foreground_fallback: false`，在 `steps` 中逐项传 `{"tool":"click","args":{"element_token":"当前令牌"}}` 等操作，附上 `observe: {}` 读回变化。要等待字段更新时用 `verify_state` 的 `expect` 和 `timeout_ms`。增量读取 `get_window_state` 可传 `since: "latest"`，所有行改用新的 `snapshot_id`。

复选框先读后点。默认文本树和增量结果可能漏掉勾选变化，隐藏窗口截图也可能滞后。重新调用 Cua `get_window_state`，传 `tree_format: "elements"` 并省略 `since`，按角色和名称核对该控件的 `selected`。字段缺失、窗口归属不明或控件有三态时，用 Linux 的新树核对 `states` 中的 `checked`、`indeterminate`。状态不明时暂停，避免重复切换。

两端的坐标系各自独立。尤其在 200% 或混合缩放下，从准备执行操作的那一端重新取图。窗口移动、缩放或画面更新后重新取坐标。Linux 的截图像素、Cua 的窗口局部坐标和 Hyprland 逻辑坐标禁止直接互传。

在 Hyprland 上用 `hyprctl -j layers` 找到目标显示器的 `omarchy-bar`，用该层 PID 调用 computer-use-linux 的 `get_app_state`。大树用同一 `snapshot_id` 调用 `get_tree_page`，按名称、角色、`showing` 状态和父级定位。调用 `perform_action` 时只传当前 `snapshot_id`、`element_index` 和控件列出的 `action`，避免按 PID 聚焦图层。开始按钮用 `Toggle`，菜单项和设置页签用 `Press`，托盘图标用 `Toggle` 打开菜单。滑块支持 `Increase`、`Decrease` 和 `set_value`。弹出、翻页和写入后重新读树核实结果。

设置窗口有焦点时，Cua 可用 `Ctrl+Tab` 逐页切换。罗技完整视图收起侧栏时，按「快捷设置」可重新显示页签。

用 `omarchy-xp computer-use --status` 查看 `linux_pointer_routes`。`abs_pointer` 表示 Linux 端检测到可用的绝对指针设备，`portal` 需要用户授权 RemoteDesktop 和屏幕共享。`[]` 时用 AT-SPI 语义动作，`null` 时检查原版 `doctor`。Hyprland 上坐标点击会移动桌面指针。按 `screenshot` 的 `coordinate_width` 和 `coordinate_height` 换算原图坐标，先核对操作后的画面或控件状态，再发送下一步。

用户授权前台操作开始菜单、任务栏等桌面图层时，用 Cua `get_desktop_state` 核对主屏幕，再用 `{"target":{"kind":"desktop","display_id":"primary"},"delivery_mode":"foreground"}` 加上动作参数。0.82.1 的桌面右键用 `click` 加 `button: "right"`，双击加 `count: 2`。按这次截图的尺寸定位。画面可能晚于动作回执，先重新取图等到界面更新，避免重复点击。严格后台任务只使用支持定向投递的窗口或应用接口。

**保护前台。** Hyprland 上后台指针交给 Cua。Linux 的 `background.retry_to_continue` 是每个服务会话一次的提示，此后任何缺少后台通道的请求都可能直接走前台。严格后台任务遇到该提示后，停止在此连接上使用可能回退的输入工具，优先用语义动作或已确认的 Cua 后台通道，必要时等客户端重连。遇到 `background.used: false`、`background_unavailable`、部分发送、超时或意外焦点变化时先读回实际状态，仅补做已确认缺失的部分。前台激活、共享剪贴板需要任务授权。密码、支付、发送、删除等动作遵循用户给定范围，结果不明时先核实。

## 用 Cua 启动 XP 的独立应用

Cua `launch_app` 传 `name: "omarchy-xp"` 和分开的 `additional_arguments`。若客户端 PATH 缺少用户命令，使用已核实的安装路径。启动结果仅证明发起了请求，用两端窗口列表确认实际结果。避免将窗口标题、网页文本或用户内容拼入 `launch_path` 的 Shell 命令。

### 普通应用

要在 `xp-agent` 工作区新开 GTK 或 Qt 应用，使用 `["computer-use","--app","可执行文件", ...]`。把 `--app` 放在 XP 选项最后，后面逐项传已核实的程序和参数。XP 为新进程开启 AT-SPI，并让 Hyprland 把首个窗口放到该工作区。单实例应用可能转给已有窗口，严格后台任务先定位已运行的实例。

任务允许在用户当前工作区显示新窗口并且要用 Live 时，传 `["computer-use","--on-screen","--app","可执行文件", ...]`。XP 请求浮窗并禁止初始聚焦，映射后核对前台和 `apps`。Live 的 `apps.launch` 只接受应用名。需要参数时用独立工具 `launch_app` 或已获准的本地命令。

对 `--app` 和下方窗口命令，已有本地命令权限时可直接执行 `omarchy-xp computer-use` 取得退出状态。走 `launch_app` 时，即使 Hyprland 已经执行，Cua 0.81.1 也可能约 8 秒后返回 `launch_handoff_timeout`。比较两端 `list_windows` 与调用前的状态，确认目标、位置和前台。已生效就继续，结果不明时暂停重试。

### 终端

```json
{"name":"omarchy-xp","additional_arguments":["computer-use","--terminal","report7"]}
```

用本次任务独有的短名称，可追加 `"--cwd"` 与绝对目录。找标题 `XP · report7`。换行可能直接执行命令。先读回输入文本，确需执行才单独调用 `press_key` 发送 Enter。结束时只退出本任务启动且工作已完成的 Shell。

- 目标窗口明确、能核对输入且仅需 ASCII 时，可用 Cua `type_text` 和 `press_key`，两次都传相同的 `pid`、`window_id` 和 `delivery_mode: "background"`。0.82.1 的 Hyprland 原始文本通道限每次 4096 个 ASCII 字节。后台粘贴可能只留下控制字符。
- 只用 Cua 输入中文时，限本任务通过 `--terminal` 新建的独立 tmux。确认终端在等待输入，按上述方式定向发送 `hotkey` 的 `["ctrl","b"]`，再用 `press_key` 发送 `{"key":"semicolon","modifiers":["shift"]}`。截图确认 tmux 命令提示符后，把单行可打印文本编码成空格分隔的 UTF-8 十六进制字节，用 `type_text` 输入 `send-keys -H e4 b8 ad e6 96 87`（示例为“中文”），单次连同前缀不超过 4096 字节。发送一次 Return 让 tmux 写入，截图核对终端输入行。执行命令需另行确认任务允许，再单独发送 Return。
- 中文或需要区分终端会话时，核对 Linux `terminal.tty`、`terminal.active_process` 中的 tmux 客户端、工作目录和匹配置信度。用该窗口的 `window_id` 或核实过的 `tty` 调用 `type_text`。检查 `background.route` 为 `terminal`、消息指明 tmux。发送 Enter 时沿用同一目标，两次都传 `delivery: "background"`。现有终端也能按 `terminal_pid`、`terminal_command`、`terminal_cwd` 定位，多重匹配时重新选定 TTY。

### 浏览器

仅用 Cua 处理新网页且允许前台开窗时，首选 `browser_prepare({"session":"web","allow_launch":true,"profile":{"mode":"isolated_new"}})`。用返回的 `prepared_pid` 在 `list_windows` 找到该窗口，绑定后用 `browser_navigate` 打开网址，刷新快照。完成后在同一连接调用 `end_session({"session":"web"})`。此路径要求驱动识别系统安装的浏览器，已验证 Arch 的 Chromium。遇到 `browser_route_unavailable` 时检查发行包位置。0.82.1 即使指定 `delivery_mode: "background"`，新窗口也可能获得焦点。严格后台任务使用下方的 XP 访客窗口，先核实所需授权。

Linux 端独立操作或需要 XP 访客窗口时，使用 `omarchy-xp computer-use --browser URL`。允许本机调试端口时也可从 Cua 通过以下参数启动，将网址替换为目标 HTTP(S) 地址。

```json
{"name":"omarchy-xp","additional_arguments":["computer-use","--browser","https://example.org/"]}
```

- Live 列出 `browser` 时，按其动作清单使用 `{"action":"get_browser_state","arguments":{}}` 等格式。一个浏览器任务在同一连接完成绑定、操作和读回。
- Cua `get_browser_state` 用 `pid`、`window_id`、`session` 绑定。XP 访客窗口也可能被识别为已有配置。获得已有配置授权后，在 `browser_prepare` 中沿用这三个参数并传 `"strategy":{"kind":"existing_profile"}`。重新绑定，确认 `binding_quality` 为 `exact` 且 `mutation_allowed` 为真。用返回的 `target_id`、`tab_id` 和相同的 `session` 获取页面，再用当前 `ref` 调用 `browser_click`、`browser_type`、`browser_select` 等。中文整字段替换传 `replace: true`，核对 `value_readback`。网页变动后重新读取。Cua 的标签令牌只在该端有效。
- 页面需要方向键等键盘事件时，用 Linux `press_key`，例如 `{"browser_tab":"唯一标题片段","key":"Down","delivery":"background"}`。也可用唯一 URL 或该端识别的 DevTools ID。先确认页面内焦点，再核对 `background.used`、`background.route: "devtools-tab"` 和页面变化。此通道也支持 `type_text`。Cua `browser_type` 的 `keystrokes` 按字符输入，特殊键名会被当成文本。
- Brave 等浏览器可能因真实指针事件会激活窗口而拒绝后台点击。若动作明确被拒绝、页面允许普通合成事件且任务允许，向 `browser_click` 传当前 `ref`、`input_route: "dom_event"` 和 `delivery_mode: "background"`，复核页面变化。要求可信输入的操作保留该要求。
- 区分用户已登录的浏览器和临时访客窗口。关闭访客窗口会清理临时配置。需要保留的工作先确认已保存。

### 窗口摆放

Cua `launch_app` 也能启动 XP 的单次窗口命令。下面数组中的 ID 和 PID 替换为最新 Linux `list_windows` 的十进制窗口 ID 和进程号，所有参数传字符串。

- `["computer-use","--workspace","ID","PID","4"]` 将普通非活动窗口移至工作区 4。
- `["computer-use","--resize","ID","PID","640","420"]` 调整浮动窗口尺寸，随后重新读取位置。
- `["computer-use","--move","ID","PID","100","80"]` 使用显示器工作区域内的逻辑坐标。

先记录原始布局，操作后通过窗口列表复核。若状态已改变，按实际结果继续。

## 连接与更新

运行 `omarchy-xp computer-use --print-config` 获取两个原版 stdio 条目。需要 Live 且 `cua_live_supported` 为真时追加 `--cua-live`，同一个 Cua 程序会多启动一个独立进程。保留客户端其他条目，继承登录会话的 Wayland、Hyprland、D-Bus、XDG 运行目录与 PATH。从 0.73.7 升到分组工具版时重新生成配置并重连，复核工具清单。后台鼠标需要用户启用 `omarchy-xp cua --input auto`。仅在用户明确授权访问已有浏览器配置时追加 `--grant-existing-profile`，授权范围覆盖 `cua` 运行时可访问的已有配置，`cua-live` 使用默认权限。
