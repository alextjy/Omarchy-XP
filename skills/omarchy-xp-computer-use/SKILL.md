---
name: omarchy-xp-computer-use
description: "Operate desktop apps on Omarchy XP / Hyprland with Cua Driver and computer-use-linux MCP. Use for Cua Live views, guarded action batches, GUI automation, background input across workspaces, terminal or browser control, and verifying desktop actions. 适用于实时窗口操控、后台跨工作区点击、中文输入、终端和网页协作。"
---

# Omarchy XP 双 MCP 桌面操作

直接使用客户端已连接的原版 MCP。按实际工具清单识别连接，客户端可能给工具名加前缀。每次动作只交给一端。切换连接前结束当前批次，另一端重新读取目标。每条连接独立管理会话、控件引用和截图。

| 连接 | 识别与用途 |
| --- | --- |
| Cua（`cua`） | 列出 `list_windows`、`get_window_state`、`launch_app`。适合跨工作区、指定窗口、启动 XP 命令和精确浏览器操作。 |
| Live（可选的 `cua-live`） | 列出 `apps`、`computer`。适合当前可见窗口的连续操作。只列出 `computer` 时，遵守客户端锁定的进程范围。 |
| Linux（`computer-use-linux`） | 列出 `get_app_state`、`focused_window`。用于 AT-SPI、后台按键、tmux、DevTools 和独立核验。 |

## 确认环境与窗口

1. 有本地命令权限时用 `omarchy-xp computer-use --status` 查看驱动版本、`cua_live_supported`、`cua_input_v3` 和依赖。只有 MCP 时按可用清单调用 Cua `health_report` 和 Linux `doctor`。锁定、会话不明或 XP 已停用时暂停 XP 操作。
2. 在可用的 Cua、Linux 连接分别调用 `list_windows`，Live 调用 `apps({})`。用 PID、应用、标题和工作区交叉确认，区分同一进程的多个窗口。每端沿用自己返回的窗口 ID。同名窗口用窗口截图或控件内容消歧。打开对话框、重启应用或切换标签后重新匹配。
3. 后台任务先记录 Linux `focused_window` 和 Cua `get_cursor_position`。本地 `omarchy-xp computer-use --windows` 还给出各显示器当前工作区、逻辑工作区域、缩放和光标。对照动作前后状态，用户正在切换窗口时让出操作。
4. Linux `get_app_state` 传目标 `window_id`、`interactive_only: true`，只读控件时加 `include_screenshot: false`。Cua `get_window_state` 传目标 `pid` 与 `window_id`。用结果确认具体字段、按钮或终端提示符。

## 可见窗口的 Live 操作

1. `--windows` 中的 `on_active_workspace` 仅表示窗口所在工作区是否正由该显示器显示。用 Live `apps({})` 核实可选进程，传 `{"select":1234}`（替换为实际 PID）。遇到 `no visible window` 或目标在未显示的 `xp-agent` 时，改用 Cua 独立工具或 Linux，保持用户工作区和焦点。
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

4. `set` 替换，`type` 插入，`point` 只取当前视图的图片坐标。用 `expect` 等待控件树中的文字，用 `wait_for` 等待画面变化（`change`）或窗口变化（`window`），`wait_ms` 最多 3000。遇到决策、提交或需要核实的动作就结束批次，核对新视图和实际应用结果。
5. 每个 `view` 只能提交一次。即使失败也要看已执行步数、剩余步骤和返回的新视图。窗口移动、弹窗、切换目标、另一端写入或用户介入后重新观察。状态不明先读回，禁止重放整批。
6. 若客户端支持资源订阅且列出了 `cua://live/preview`，可订阅并在更新通知后读取最新预览。预览和 `replay` 中的历史帧只供查看。Hyprland 返回 `sampled` 时画面按需采样。结束或交接时取消订阅并调用 `computer({"stop":true})`，释放观察和预览。

## 选择投递方式

| 目标 | 操作与验证 |
| --- | --- |
| 可访问控件 | Linux `perform_action` 和 `set_value` 用最新 `snapshot_id`、`element_index`，省略 `delivery`。`action` 取控件实际列出的动作，先读勾选状态。整字段替换用 `set_value` 并检查 `verified`。插入时用 `type_text` 指定元素和 `delivery: "background"`。新树会替换上次快照。 |
| 后台鼠标 | 确认 Cua 输入通道可用并能定向该窗口。Cua `click`、`double_click`、`right_click`、`scroll`、`drag` 用目标 PID、窗口 ID 和 `delivery_mode: "background"`。点击优先用该端的 `element_token`，有 `ui_tree_revision` 时带上。按图点击用该窗口最新截图的局部坐标，支持时带一次性 `capture_id`。 |
| Qt、浏览器等的后台键盘 | Linux `press_key` 或 `type_text` 传 `window_id` 与 `delivery: "background"`，检查 `background.used`、`background.route` 和应用结果。`hyprland-send-key-state` 依赖 US 键位和应用内部焦点。中文优先走可编辑控件、tmux 或 DevTools。 |
| 读回 | 点击后在另一端查看控件状态、窗口截图、终端输出或网页 DOM。Linux `include_tree` 会产生新快照。Cua 的 `session` 标识在同一任务内保持一致。 |

跨工作区连续操作优先用 Cua `run_steps`，指定 `pid`、`window_id`、`delivery_mode: "background"`、`foreground_fallback: false`，在 `steps` 中逐项传 `{"tool":"click","args":{"element_token":"当前令牌"}}` 等操作，附上 `observe: {}` 读回变化。要等待字段更新时用 `verify_state` 的 `expect` 和 `timeout_ms`。增量读取 `get_window_state` 可传 `since: "latest"`，所有行改用新的 `snapshot_id`。控件差异可能漏掉勾选状态，隐藏窗口截图也可能滞后，用 Linux 的新树核对 `states` 中的 `checked`。

两端的坐标系各自独立。尤其在 200% 或混合缩放下，从准备执行操作的那一端重新取图。窗口移动、缩放或画面更新后重新取坐标。Linux 的截图像素、Cua 的窗口局部坐标和 Hyprland 逻辑坐标禁止直接互传。

用户授权前台操作开始菜单、任务栏等桌面图层时，用 Cua `get_desktop_state` 核对主屏幕，再用 `{"target":{"kind":"desktop","display_id":"primary"},"delivery_mode":"foreground"}` 加上动作参数。弹窗出现或焦点改变后刷新截图。严格后台任务只使用支持定向投递的窗口或应用接口。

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

用本次任务独有的短名称，可追加 `"--cwd"` 与绝对目录。找标题 `XP · report7`，核对 Linux `terminal.tty`、`terminal.active_process` 中的 tmux 客户端、工作目录和匹配置信度。用该窗口的 `window_id` 或核实过的 `tty` 调用 `type_text`。检查 `background.route` 为 `terminal`、消息指明 tmux，读回文本，确需执行才单独调用 `press_key` 发送 Enter。两次都指定同一目标和 `delivery: "background"`。换行可能直接执行命令。现有终端也能按 `terminal_pid`、`terminal_command`、`terminal_cwd` 定位，多重匹配时重新选定 TTY。结束时只退出本任务启动且工作已完成的 Shell。

### 浏览器

用户需要独立临时浏览器且允许本机调试端口时使用以下参数，将网址替换为目标 HTTP(S) 地址。

```json
{"name":"omarchy-xp","additional_arguments":["computer-use","--browser","https://example.org/"]}
```

- Linux `type_text` 和 `press_key` 的 `browser_tab` 使用唯一 URL、标题片段或该端识别的 DevTools ID。先确认页面内焦点，再核对返回的 `devtools-tab` 和字段值。
- Live 列出 `browser` 时，按其动作清单使用 `{"action":"get_browser_state","arguments":{}}` 等格式。一个浏览器任务在同一连接完成绑定、操作和读回。
- Cua `get_browser_state` 用 `pid`、`window_id`、`session` 绑定。需要授权时核实客户端已获准附加该配置，按工具提示调用 `browser_prepare` 后重新绑定。用返回的 `target_id`、`tab_id`、`session` 获取页面，再用当前引用调用 `browser_click`、`browser_type`、`browser_select` 等。网页变动后重新读取。Cua 的标签令牌只在该端有效。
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
