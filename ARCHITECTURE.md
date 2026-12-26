# 模块与状态流转

表中记录跨事件、进程或重启保留的状态，以及决定下一步的条件。安装入口和 `luna_installer/` 位于仓库根目录，桌面和窗口模块位于 `alextjy.luna/`，「我的电脑」位于 `alextjy.luna/files/src/`。

互斥阶段由一处枚举、请求或当前对象表示。视图从它推导可见性和可用操作。可独立变化的条件分别记录，例如总览的映射确认、进程的退出结果、文件的写入错误。异步完成时核对发起请求的对象、版本或目标身份。持久化状态沿用既有文件格式，先判断阶段再执行恢复。

## K1 组件与宿主

[独立组件库](k1/README.md) 维护布局、控件、字体、图标和过渡。宿主向组件提供已经过校验的状态、翻译、权限与命令。样式适配层把 Shell 提供的缩放和减少动画状态传入 `metrics`，原有键盘与无障碍入口继续由原控件处理。

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `k1/build.py`、`k1/lint.py`、`tools/k1` | 从 `tokens.json`、字体匹配表与 QML 类型生成各端绑定。图标母版经映射生成应用资源和 Qt 标准提示图。检查阶段只读比对，缺失资源、宿主反向引用、绑定过期或样式越界时返回失败。 |
| `luna_installer/stage_k1.py` | 构建时在暂存插件内部复制运行资源并改写本地导入，生成兼容旧进程的 Fontconfig 入口。独立锁屏插件使用同样的暂存逻辑。复制品随各插件生命周期更新与恢复。 |
| `k1/qml`、`ThemeSettings.qml`、`ResourceViewer.qml` | 窗口内 `Page` 根据导航宽度和覆盖状态定位，页首与底部动作共用内容边界。诊断和 MCP 分区向 `ActionRow` 提供可用命令，预览、复制与反馈常驻内容底栏。搜索结果可将焦点直接移到对应按钮。窄窗收起导航，表单字段换行。复选项发出请求，草稿或写入回执决定选中状态。 |
| `SettingsWindow.qml`、`BarWidget.qml`、`k1/qml/WindowZoom.qml` | 打开子窗口前按来源地址查询实际位置，按屏幕坐标换算到目标图层。用请求序号丢弃迟到结果，超时回退到窗口已知位置。关闭时回到来源，完成后卸载。 |
| `fcitx5/theme.conf.in`、`abc.py` | `tools/k1` 从颜色和间距角色生成 ClassicUI 候选框与菜单，并校验翻页图标。启用时读取字体栈、字号和托盘配色。升级沿用 `pending_fonts` 记录，仅更新仍由主题管理的项。停用时按原记录恢复。 |
| `k1/qt`、`files/src/skin.cpp` | `K1::install` 注册样式和字体，宿主补充无障碍和文件图标。选页、结果与导航宽度由实际控件驱动。长值通过工具提示和无障碍名称保留全文。 |
| `k1/android`、`android/build.sh`、`K1.java` | 构建时注入资源、字体与九宫格。应用提供资源 ID，`K1Views.launch` 记录按钮可见区域的屏幕坐标。根视图接收系统安全边距并作为一个转场组运动。中途返回时按当前位移和比例计算剩余时长。缺少有效来源或禁用动画时立即切换。 |

## 安装、切换和卸载

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `install.sh`、`luna update` | 查询 GitHub 最新稳定版，首次稳定版前按数字选最高候选版。默认更新与检查共用版本比较，以安装记录为准，旧记录缺版本时读取源码 VERSION。仅下载更高版本，稳定版保持稳定渠道。获取安装锁后复核起始版本。显式 `--version` 可重装或降级。下载、校验 SHA-256 和解包在临时目录完成。 |
| `ThemeUpdates.qml`、`luna_installer/releases.py` | 主任务栏解锁后按报告调度。`starting` 等待新报告 12 秒，`checking` 最长 90 秒，`installing` 最长 1 小时。只接收本次启动之后的有效报告。按版本、时间和状态显示 `available`、`current` 或 `failed`，停用回到 `idle`。检查和安装共用锁并原子更新报告。锁被占用时跳过定时任务，手动请求返回忙。旧记录用 VERSION 比较发行版，复核时保留原记录的空版本。手动安装重查版本，定时安装复核开关。加锁及构建后复核版本、主题和用户设置。 |
| `diagnostics.py`、`AboutSettings.qml` | 依赖检查与安装预检共用探测逻辑。诊断只输出已知标签、状态、数字和版本。设置页按可见性和语言取消旧请求，读取 JSON 结果，允许复制脱敏文本。 |
| `luna`、`luna_installer/lifecycle.py`、`journal.Phase` | 会话锁串行化写入。无记录 → `preparing` → `applying` → `installed` → `removing` → 无记录。旧记录从 `ready` 推导阶段。准备失败清理暂存区，应用失败按写入前的清单恢复。构建后复核锁屏，恢复 `rolling_back` 时只执行一次回滚。 |
| `Journal.begin/commit_upgrade`、`upgrade_state` | 首次覆盖前备份原件，记录 shell.json 的摘要或缺失状态。升级在 `luna-install/upgrade` 保存起点和被替换的回滚记录。核验备份、合并新增目标后原子发布主清单。`ABSENT` 表示无升级，主清单事务 ID 相同为 `COMMITTED`，清理旧回滚记录。不同为 `INTERRUPTED`，清理新建记录并撤销升级。 |
| `lifecycle.rollback` | 跨版本升级保留上一版的逆向写入计划和原清单。同版本重装把新写入的文件和启动项合入计划，沿用首次备份并更新预期内容。回滚前核对清单覆盖范围、桌面与启动文件备份及当前内容。旧重装记录漏项时停止。写入 `rolling_back` 后还原并切回旧清单，中断时下次启动接续。可选组件独立记录所有权。 |
| `Journal.restore`、`legacy.py` | 原内容、预期内容和当前内容做三方比较。已恢复则跳过，仍属项目则还原或移除，冲突则保留现状并另存原件。子项先于父目录。撤销前核对脚本路径和 shell.json 的实际目标。旧版手工安装须核实发行文件清单及先前主题才可迁移。 |
| `desktop.py`、`luna-bar` | 准备插件、可执行文件、主题和钩子 → 发布 → 应用主题 → 核验布局、窗口装饰和锁屏。更新运行中的任务栏代码时与锁屏共用一次 Shell 重启，避免旧的 QML 缓存继续响应。横向任务栏须通过 `omarchy-shell alextjy.luna ping`。主题钩子取得锁后重读实际主题，处理快速切换。切出时停用集成，重新进入时重新取基线。卸载时沿用用户主动切换到的其他主题。 |
| `layout.py` | 首次启用保存 bar、dock，隐藏 dock。按 `layoutVersion` 迁移到 v4。v1、v2 迁移和直接退出都用 `pocket_layout` 找回分组成员。切出时还原主题覆盖的部分。同名部件先匹配完整配置，再匹配可唯一对应的设置。归属不明时保留当前分区和配置。 |
| `icons.py`、`sound.py`、`abc.py` | `selection_action` 根据内容、时间和渲染进度选取 keep、select、render、restore 或 release。渲染释放锁后通过 `luna_state.record_is_current` 核对原记录。音效 `preference_phase` 分 unmanaged、applying、active，链接另记归属。ClassicUI 的 `config_phase` 区分首次写入、样式更新、已启用及路径重定向，恢复时只处理原目标。 |
| `files/integration.py` | `chooser_phase` 从 registering 到 reloading、active 或 restoring，重载返回后复核记录身份。`launcher_state` 判定启动器归属。`association_phase` 从 inactive 到 activating、active 或 upgrading，新增类型先记原默认项，恢复时跳过用户的改选。配置和记录通过 `luna_state.py` 原子替换。 |
| `icons.py`、`sound.py`、`abc.py`、`files/integration.py` | 各自维护激活记录。图标核对选择时间和渲染完成状态，音效核对 GSettings 和链接，输入法按键恢复 ClassicUI。文件关联选择通用或 Hyprland 专属清单，升级只补新类型，退出时去除受管关联。 |
| `NearbySettings.qml`、`NearbyControl.qml`、`LunaPreferences.qml` | 系统配对 → 两分钟内接收候选手机的有效签名 → 用户核对指纹前 16 位十六进制 → 保存完整 SHA-256 指纹、`near` 和 `mode` 到 `nearby`。首次绑定时 `omarchy-hw-laptop` 识别的笔记本默认 `lid`，其他设备默认 `off`。保留原有模式。关闭时在设置页或两分钟的显式预览窗口内接收信号。取消、锁屏、超时或关闭发起配对的页面会清空候选，解绑删除该项。启用后读取锁屏服务的只读 `nearbyStatus`。 |
| `lock/NearbyRadio.qml`、`lock/proximity/`、`android/` | 电脑通过 Qt D-Bus 注册 BlueZ 外设，Android 前台服务连接已配对的电脑，订阅加密通知。每两秒产生一个 16 字节挑战，手机读取 RSSI，用 Keystore 的 P-256 私钥签署协议标识、挑战和读数。OpenSSL 在 1.8 秒内验签，核对公钥指纹和 logind 本地活动 Wayland 会话后，由子进程管道送出一次读数。BlueZ 停止通知、最后一次有效读数的设备断开低功耗蓝牙或设备被移除时废弃挑战，清除配对候选、触控时间与信号样本，保留离开检测资格和最后读数的失联计时。休眠时废弃挑战，进程退出后七秒重试。手机启动、蓝牙恢复或签名写入成功后再次断线时优先直连。首次回调超时或连接失败后交替使用后台等待（45 秒）和直连（12 秒），重试间隔 5 秒。仅建立链路时不重置重试顺序。订阅及读数写入收到 ATT 0x05 时提示自动重试并检查配对弹窗，订阅回调超时单独提示检查配对弹窗。关闭蓝牙时释放 GATT，旧连接回调失效。 |
| `lock/Nearby.js`、`lock/NearbyLock.qml` 合盖模式 | 独立的 `luna-nearby --lid` 进程监听 logind 的 `LidClosed` 和 `PrepareForSleep`，初始状态仅作基准。合盖立即请求锁屏，保留这次锁跨合盖休眠的资格。开盖或开盖恢复时清除旧样本，30 秒内收到连续三次达标、跨度至少三秒的签名读数才自动解锁。持续合盖、普通唤醒和指针输入均不能触发解锁。 |
| `lock/Nearby.js`、`lock/NearbyLock.qml` 离开模式 | 三次强信号持续至少三秒 → 检测离开 → 三点中位数低于返回阈值 12 dB 达八秒或失联二十秒，且空闲五秒 → `beginLock()`。`touch`、`auto` 模式可解锁这一次锁，睡眠重置资格。`touch` 还要求最近五秒有输入且其后收到新读数。所有模式均在锁面安全就绪后验证靠近，复查偏好后调用 `finishUnlock()`。手动锁屏、开始输入密码、偏好或主题切换清除资格。 |
| `abcm.py`、`abcm_group.py`、`abcm/` | 安装器记录新增的 Rime 和 PyYAML 软件包。主题钩子与设置页共用文件锁和 `luna-abcm.json` 激活记录。首次保存原状 → 临时目录编译 → 发布独立的方案、索引和脚本 → 通过 Fcitx5 D-Bus 更新当前分组，离线时编辑 profile。停用时按记录撤销仍属 Luna 的设置，保留学习数据。回滚和卸载先恢复输入法再撤销新增的软件包。 |
| `AbcmSettings.qml`、`abcm.py` | 首次访问读取默认方案和用户偏好 → 常用控件与各分区 JSON 共用草稿 → 应用时核对版本摘要并验证方案 → 编译、重载并保存差异。失败时保留草稿并恢复上次配置。输入法测试见 `tests/abcm_tests.py`，包所有权与回滚见仓库根目录的 `tests/test_installation.py`。 |
| `luna-lock`、`lock/Luna*.qml` | 原生锁屏 → 校验并准备本机版本的克隆 → 等待服务可用。热升级重启失败回换前一个目录。输入、验证、指纹、失败和唤醒由原生服务推进，视图同步提示与焦点。 |
| `luna.lua`、`session/omarchy-launch-shell` | XP 取消 Hyprland 对默认启动遮罩的等待。登录时按 Omarchy 的会话 ID 原子更新本次壁纸开场标记，原生启动器直接启动 Shell。首次设置交给 Omarchy。退出主题时恢复搜索路径。`colors.toml` 的提示强调色沿用选区蓝，让仍按四项配色判断的旧镜像显示原生界面。 |
| `luna_installer/boot.py`、`Desktop.retire_cover` | 升级按摘要清理旧主题和插件中的遮罩，清单用空值记录删除。仅有旧版 boot 记录时才备份并按配置、钩子、资源的顺序移除受管启动文件，重建镜像后清除主记录。回滚清单的空 boot 与 boot_upgrade 标明删除前的摘要或缺失状态，恢复时核验备份，先恢复资源再启用钩子。保留用户改动，兼容旧版文件名列表。CLI 的 `--desktop-only` 和 MCP 的 `desktopOnly` 可暂缓镜像清理。 |
| `luna_installer/components.py`、`files/src/components.cpp` | 可用或缺失 → 确认 → 安装 → 验证。Mole 校验后发布到专用目录。age 与 VeraCrypt 等系统包记录新增项与安装标记，卸载时逐层检查依赖、重装和配置变化。 |
| `luna_installer/cryptomator.py` | 独立探测 CLI 与桌面程序。按架构下载 → 核对 SHA-256、运行时和版本 → 记录文件身份、权限和摘要 → 同文件系统独占发布。卸载时保留已有程序与用户改动。 |

## CLI、MCP 与图形界面

XP 的每个内置功能和设置都需要对应的 CLI 与 MCP 调用。新增、删除、改名或修改参数时，同步维护三端、下表中的状态持有者、内置 [Agent Skill](skills/omarchy-xp/SKILL.md)、[使用指南](docs/guide.md#无头配置与内置操作)和回归测试。以操作目标、状态变化、默认值、可选范围和失败行为核对 1:1 对应。例如在文件选择器中选中的路径是无头操作的参数，确认对话框对应目标快照和确认字段。焦点、悬停、选区、翻页和窗口内的导航历史由当前视图持有。需要观察这些画面状态时，Agent 通过 Cua 或 computer-use-linux 的独立连接访问。

`luna` 按请求加载命令模块，`widget` 独立解析，控制命令只注册所选组，顶层帮助和未知命令列出完整目录。

`luna_installer/control/catalog.py` 定义操作 ID、嵌套参数、所需权限、会话和后台执行能力。`cli.py` 的 `run`、`server.py` 的 `run_action` 及专用 MCP 工具都调用 `control.execute()`。CLI 的 `capabilities 操作名` 与 MCP 的 `list_capabilities` 返回同一份参数定义。MCP 的授权范围由启动参数决定，执行前再校验字段和权限。`conditionalScopes` 按参数追加权限，Mole 卸载需要 `files` 和 `packages`。主题写入按直接变更和联动变更逐键检查，后台任务按原操作检查。系统服务、窗口和设备的调用沿用当前账户、Omarchy 和 Wayland 的授权。

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `common.py`、`cua.session_environment` | 识别会话 → 校验 Hyprland 与 Shell 锁状态 → 复核主题和实例。会话不明确、锁状态未知或协议失配时返回错误。仅在缺少桌面会话或 XP 未激活时允许离线偏好读写。 |
| `Settings.js`、`LunaPreferences.qml`、`Headless.qml` | 统一默认值、规则、修饰键互换、排序和布局。开启自动排列按当前桌面坐标排序。离线时按已设行数换算旧索引，缺少几何信息时在各坐标类型原有的槽位内排序。窗口页重置保留触控页的 holdTime、turnAngle，完整重置恢复所有已知项。在线经主任务栏的 `ShellIpc.control` 读取本次私有请求，串行调用 FileView 保存。离线用匿名内存文件作为 Qt Core 的标准输入，确保大布局和进程列表能完整读取。保存时持锁复核源文件，原子替换并读回。保留未知配置，损坏时停止写入。 |
| `NearbyControl.qml`、`control/actions.py` | 主任务栏持有唯一配对窗口，页面和 `nearby.*` 共用读数及写入入口。CLI/MCP 要求已解锁的 XP 会话和 devices、security。trust 复核完整候选指纹、三次读数和最近五秒内的有效信号。绑定、模式切换、解绑要求确认。主题导出和快照排除手机授权。 |
| `android/AndroidManifest.xml`、`MainActivity`、`android/build.sh` | 所有移动端功能共用 Omarchy XP 应用、包名 `io.github.alextjy.omarchyxp`、签名和 `omarchyxp.apk`。后续功能也从同一首页进入。随行锁通过 `NearbyActivity` 按需申请权限，通知返回随行锁。随手栏保留系统分享入口。剪贴板和远程桌面通过 `Tailnet` 校验地址、VPN 路由并绑定套接字，分别配对，默认网络失效时关闭连接。 |
| `NearbySettings.qml`、`RemoteControl.qml`、`control/actions.py` | 设置页沿用 `nearbyTab`。主任务栏、CLI、MCP 和手机共用 `run`。窗口使用 `Tasks.liveOrder` 的实时对象与 Hyprland stableId，尚无标识时分配限该窗口生命周期的临时标识。切换走 `Tasks.switchTo`，启动前用 `Desktop.shortcuts` 与已解析应用的交集复核，再走 `Desktop.activate`。仅连接时订阅变化，36 毫秒内合并更新，相同列表跳过发送。 |
| `capture/remote.cpp`、`RemoteClient` | 明确开启后在 `tailscale0` 及其 IPv4 监听 TCP 47931。无网卡时进入 `starting`，异步确认用户态 Tailscale 在线后仅监听回环同端口，向手机显示本机 Tailscale IPv4。就绪后进入 `waiting`。八位一次性码有效两分钟，五次拒绝或超时进入 `expired`。用 `tailscale whois` 按 TCP 来源地址和端口核对远端节点地址及 StableID，拒绝无节点映射的本地连接。成功进入 `connected`。断流或 20 秒无请求进入 `paused`，同一节点与内存凭据五分钟内可恢复。停止、电脑锁屏或退出主题释放连接与凭据，接口消失、用户态离线或本机节点变化进入 `failed`。 |
| `capture/capture.cpp`、`RemoteActivity`、`RemoteScreen` | 桌面标签申请当前显示器的 Wayland 输出流和虚拟指针。后台线程缩放到最长边 1440，比较上次画面，发送 JPEG 差异矩形。最多两帧待确认，电池模式延长采样间隔。切页按请求序号丢弃旧回执，重开或切换输出使旧 `frame` 失效，释放指针并终止键盘进程。输入前复核画面和动作，`wtype` 从标准输入读取文字。 |
| `PhoneClipboard.qml`、`control/phone_clipboard.py`、Android `ShelfClipboard` | 主任务栏共享开关。开启后启动一次 Python 进程，在 Tailscale IPv4 或用户态转发的回环地址监听 TCP 47652。两分钟内核对一次性八位码、Tailscale whois 身份和在线 Android 节点，最多尝试五次。成功即关闭监听，用 UTF-8 JSON Lines 双向传递新文本，最多 128 KiB。复用 Omarchy 新复制事件，手机用前台监听器，双方过滤回声。关闭、失去手机前台、锁屏、断开后销毁连接。CLI/MCP 的 `phoneShelf.syncClipboard` 与 `phoneShelf.clipboardStatus` 需要已解锁的实时会话和 desktop、network、devices、files、transfer。 |
| `ShelfActivity`、`ShelfEditor`、`ShelfStore`、`ShelfProvider`、`control/phone_shelf.py` | Android 随手栏在私有目录中保存 Markdown、文件、手动片段和收藏。界面与 `phoneShelf.*` 共用存储、版本复核和原子写入。输出分享仅授予指定版本的读取权。CLI/MCP 需要 devices、files、transfer，经已授权 ADB 的 shell UID 发送一次性请求，在手机解锁且随手栏位于前台时执行。内容经标准流传输。 |
| `StartMenu.qml`、`BarWidget.qml`、`Desktop.qml` | 从同一菜单模型刷新可见条件和动态内容 → 按父菜单、条目标识和版本核对 → 仅在启用且已确认时激活。实际命令来自现有菜单。快捷方式增删核对列表，撤销核对移除记录并恢复原位置。通知正文和历史需 notifications 授权，激活通知或菜单另需 menu 授权，版本变化后重新读取。 |
| `ResourceStats.js`、`ResourceSampler.qml`、`ResourceViewer.qml` | 进程筛选、分组和排序复用 processRows。独立查询在子进程内用两轮读数计算速率，只返回第二轮。`resources.snapshot` 按模式采样，`resources.processes` 只读 CPU 计数和进程。查看器暂停期间，`resources.history` 从冻结的时间线截取已有读数。 |
| `frame/frame.cpp`、`workspaces.lua`、`TouchOptions.js` | 窗口操作复核地址和 PID 后交给 Luna 窗口插件。网格由目标动作和行列数决定。工作区动作作用于当前显示器，重排复用任务栏拖放逻辑。触控规则中音量、亮度和媒体等系统动作通过 Omarchy 已注册的全局绑定执行。 |
| `preferences.py` | 校验整个补丁和预期值，区分布尔值和数字，预览只返回差异。快照记录已知主题键，恢复重新经过现行规则和权限检查。快照及任务记录由用户通过各自的 delete 操作移除。 |
| `files/src/control.cpp`、`catalog.cpp`、`commands.cpp` | 文件程序在创建 QApplication 前选择 QCoreApplication。原生协议带版本。两端共用目录视图键、工具栏顺序、Catalog 排序筛选、硬链接占用统计及 DiskTree 排名。关闭 rememberViews 后读写全局视图。剪贴板粘贴核对原选择，清空回收站逐项核对未筛选清单的路径和文件身份。撤销沿用 Files::apply。 |
| `preview.cpp`、`pictures.cpp`、`archives.cpp` | 文件和压缩包成员共用预览读取。图片按查看器顺序切换、缩放和旋转，PDF 按页读取，音视频按偏移量分块。压缩包成员提取至私有临时目录并核对实际路径。批量图片压缩沿用原生编码和同名处理。 |
| `control/jobs.py`、`receive.cpp` | 持有任务锁时为 running。进度和结果分别原子写入。压缩任务请求暂停后为 pausing，原生工作线程挂起后为 paused，继续时移除暂停标记。取消只结束本任务进程组，进程意外消失标记 interrupted。LocalSend 每次邀请均有独立 offer，允许拒绝或确认时更换目标目录。 |
| `control/actions.py`、`packages.py`、`clamav*.cpp` | 软件包按来源、安装类型和关键字筛选。多选提交一次目标列表，复用更新脚本。扫描选项沿用原生 QSettings 和默认值。历史按待处理、隔离、已处理筛选，操作前按记录 ID 复核状态。报告按新文件保存。分析先生成脱敏文本，外发前核对原文和确认字段，调用默认 Agent 需要 security、transfer 和 agent。 |
| `control/system.py`、`control/network.py` | 每次探测 Omarchy 当前值、候选项和服务接口。离线可读取本机设置，依赖会话的读数报告不可用，系统写入需要已解锁的会话。Tailscale 筛选保留设备标识，Mihomo 搜索保留规则原索引，变更前核对规则内容和启用状态，切换节点后复核固定选择。服务密钥留在本机，Syncthing 和 Mihomo 只连本机回环地址。 |
| `Desktop.refresh_frame`、`frame/build`、`luna.lua` | 在现有更新、启动和切回主题钩子中核对受管源码与安装记录。Hyprland 版本头或依赖版本变化后在安装私有目录按原模块名缓存重建结果，成功后发布指针。重新加载前检查当前会话、运行文件和映射库。加载时检查版本和原生 ABI，失败保留原库。回滚按对应的原模块名找缓存。 |

### 三端对应检查

- `tests/test_parity.py` 从 QML 设置页和控件、动态方向键、桌面菜单、窗口插件动作、Qt 菜单和按钮、原生设置字段反查能力与参数。Qt 按源文件核对静态和动态按钮，避免同名操作相互掩盖。把界面映射与快照、任务管理等辅助操作合并，与注册表双向比较。引入新的控件生成方式时，扩展相应的提取规则和操作映射。删除或改名时清理旧映射和分发入口。
- `tests/test_control.py` 启动真实 CLI 和 stdio MCP，对照操作名、参数结构与授权，检查所有命令的解析和 MCP 对额外参数的拒绝。跨入口写入和读回主题偏好及大布局，覆盖冲突、锁屏、版本失配及权限不足。运行 `./tools/ci tests` 可单独检查 Python 和 QML。
- `alextjy.luna/files/tests/control_tests.py` 经启动器和编译后的文件程序验证无显示环境下的操作。Qt 组件交互由同目录的 C++ 测试验证。`./tools/check` 在隔离目录构建并运行上述测试。新增有副作用的入口要补成功、拒绝、过期和恢复场景。涉及 Shell 或合成器的变化，另在隔离桌面验证实际会话接口。

## 桌面与设置

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `ThemeSettings.qml`、`Desktop.qml`、`files/src/language.cpp`、`luna_i18n.py` | 经草稿确认进入 Omarchy 语言选择器。Shell 监听 `OMARCHY_LANGUAGE_FILE` 或用户配置目录的 `omarchy/language`，界面绑定随语言重算。原生常驻进程在没有可见窗口时重载词典与字体，文件替换或删除后重新监听。脚本启动时读一次，卸载后仍可输出结果。 |
| `LunaTranslations.qml`、`LunaFonts.qml`、`k1/fonts/families.json` | 显示语言变更后重选语言目录与系统字体。桌面和锁屏共用地区回退逻辑和匹配顺序。原生窗口和命令行识别 POSIX 语言别名，回退到基础语言，再回退到英文。 |
| `OmarchySettings.qml`、`OmarchyPlugins.qml`、`OmarchyControl.qml`、`omarchy_control.py` | 无 `job` 时允许读取或确认写入。进入 `reading` 或 `running`，隐藏时转 `retiring`。取消读取，已确认的写入继续。过期回调只释放请求，重新显示后回读。后端在锁内复核目标。 |
| `DesktopShortcuts.js`、`DesktopDrop.js`、`StartNavigation.js` | 分别计算快捷方式次序与撤销、拖放目标与操作、开始菜单键盘移动与激活。对应 QML 入口负责焦点、文件操作和持久化。 |
| `SettingsNavigation.qml`、`SettingsSection.qml`、`ResourceSettings.qml` | 导航维护分类与搜索，分区组件管理页面可见性，资源页绑定预览和选择。主设置页统一提交偏好。 |
| `BarWidget.qml`、`TrayButton.qml`、`CalendarStyle.qml`、`NotificationStyle.qml` | 通过 Qt 的 Accessible 接口复用当前按钮、菜单项、日期和通知动作。按键展开托盘后留出读取时间，子菜单变动时重建条目。锁屏、遮挡和通知脱敏状态约束可用动作。 |
| `SettingsNavigation.qml`、`ThemeSettings.qml`、`SettingsSlider.qml` | 页签支持 Press 和 Show on Screen。隐藏页收起占位，滑块的 Increase、Decrease 和数值写入回到同一偏好。CLI 与内置 MCP 复用配置校验及保存入口。 |
| `BarWidget.qml`、`Desktop.qml` | 同一任务栏左侧和托盘实例共享主实例。主实例负责设置、IPC 和采样，输出变化重新选主。桌面遮罩只承载菜单和选择器。锁屏隐藏表面并保护未完成的编辑。 |
| `WidgetSettings.qml`、`WidgetService.qml`、`control/actions.py` | 设置页将创建、校验预览和安装排入主实例队列。`run widget.*` 和 MCP `run_action` 共用操作表，复用 `luna widget` 的包处理和实例命令。新建目录写入模板与三语词典。校验、预览使用离线样例，预览返回内存中的 PNG，目录变化后丢弃旧结果。按原 ID 安装后更新已有实例。 |
| `luna widget`、`luna_installer/widgets.py`、`widget_packages.py` | 取得用户锁 → 读版本化布局 → 校验与暂存包 → 隔离渲染 → 原子写入新布局 → 清理旧版本。失败时保留现有版本。回滚交换两个可用版本。修复损坏包时保留上一版，直接回滚时移除损坏版本的引用，保留本地改动。技能安装写所有权记录，显式移除与主题卸载按摘要保护用户改动。 |
| `WidgetService.qml`、`DesktopWidgets.qml`、`WidgetLayout.js`、`WidgetSettings.qml` | 主实例串行提交，监听 `luna-widgets.json` 的创建、替换和删除，各输出按稳定实例键显示。先放手动位置，再查找空闲矩形。拖动松手提交，取消保留原值。断屏只临时回主屏。倒计时按绝对时间到期，通知前复核实例和截止时间。 |
| `WidgetSources.js`、`DesktopWidgets.qml`、`WidgetRequest.qml` | 按全局与实例偏好订阅共享采样、UPower、MPRIS 和更新报告。仅提取声明的标量，通过标准输入传给宿主。实时 QML 绑定本机读数，隔离视图和 Python 按周期读快照。参数变化取消旧请求，锁屏和遮挡暂停刷新。 |
| `widgets/WidgetCard.qml`、`widget_data.py`、`widget_render.py` | 宿主合并命名 HTTPS 数据源、本机组件及专用目录的 JSON，按 URL 加锁、缓存和回退。各源独立报告离线、禁用、缺失和失败。QML 从 `api.sources` 读取，脚本选择 `providerInput: sources` 后接收同一快照。验证和预览使用样例。自定义组件按信任方式载入或隔离出图。 |
| `StartMenu.qml`、`Cascade.qml`、`ApplicationSearch.js` | 关闭 → 根菜单 → 搜索或子级 → 返回或执行。应用或语言变化时重建名称和关键词索引，开始菜单与 `apps.list` 共用匹配顺序。键盘选中保持到指针移动。异步提供者、分隔符、禁用项和移出延迟共同约束展开。 |
| `TaskModel.js`、`Tasks.qml` | 主任务栏按窗口标识排序，各屏共享顺序，单独维护几何与拖动状态。最小化窗口记住原工作区。任务栏和总览激活被最大化窗口遮住的平铺窗口时，原生窗框先将目标转为浮动，再由任务栏请求焦点，保留原窗口的最大化状态。按下冻结顺序 → 越过阈值拖动 → 验证并提交或取消。悬停延迟预览，按下、离开、窗口消失时取消。 |
| `Expose.qml`、`WindowPreview.qml`、`WorkspacePreview.qml` | 按住快捷键 → 等待显示 → 工作区和窗口选择 → 接受或取消。短按直接切换，已经映射的总览等表面关闭后激活目标。目标消失时重算选择。 |
| `WindowFeed.qml`、`PreviewWindows.js`、`capture/Feed.qml`、`capture/capture.cpp` | 按稳定标识发现窗口 → 协商会话 → 请求缓冲区 → 收帧 → 定时刷新。同一事件循环内合并多屏预览请求。尺寸变化换缓冲，无法捕获时回退图标，最后一个消费者退出时释放会话和挂起豁免。 |
| `DesktopIcons.qml`、`DesktopLayout.js` | 空闲 → 按住图标、背景或右键 → 框选、拖动、放下或撤销。Esc 恢复选择和焦点。手动布局先保留已有格位，再按屏幕边界修正导入起点。切回自动排列时按旧版格位索引恢复顺序。小屏临时位移保留原位置。导入等候所有标识到齐或超时。 |
| `DesktopFiles.qml`、`DesktopLocations.qml`、`desktop-files` | 监听收藏、桌面、回收站和剪贴板 → 合并刷新 → 仅在目录内容或元数据变化时更新图标列表。菜单、F5 和 `desktop.refresh` 清除选择，复用图标和已有缩略图。可见时闪动 60 毫秒，减少动画时跳过。文件操作串行，缩略图按批次丢弃旧结果。区分复制、剪切、链接和虚拟快捷方式。 |
| `ShelfSettings.qml`、`ShelfOptions.js`、`EdgeShelf.qml`、`ShelfPanel.qml` | 每屏边缘命中 → 等待或拖入即开 → 编辑、保持展开或移出收回。提前离开取消等待，主动关闭须移出后再触发。AT-SPI 打开时自动收回延长到 15 秒，指针进入后恢复常规收回间隔。`frame.cpp` 按输入区域补发指针离开事件。桌面图标抓取和外部拖放共用投递入口。锁屏、总览和桌面菜单等遮罩隐藏面板，收回完成且无待处理请求时释放内容。 |
| `ShelfDocument.qml`、`ShelfTasks.qml`、`ShelfEntries.qml`、`ShelfRequest.qml`、`shelf.py` | 每次展开按存放目录和模块顺序恢复待处理的编辑与复制。连续输入合并写入，收起或切换文档时立即提交，回执只更新文件身份。勾选任务时保留原标记格式和间距，收藏的文本保留原换行符。目录锁串行化多屏写入，版本冲突保留两个副本，失败保留草稿。剪贴板复用 Omarchy 历史，收藏独立保存，文件交给 `desktop.cpp` 的 `shelf-copy`。 |
| `frame/selection.hpp`、`ShelfClipboard.qml`、`clipboard.sources` | 复制时核对焦点窗口与 Wayland 数据源，XWayland 仅参考焦点。按文本和 PNG 分别关联 Omarchy 的新收录事件及历史首条，超时、冲突或排除项标记未知。主任务栏持有内存关联，历史按原文或图片路径、代次及 inode 核对，收藏按写入回执的文件版本匹配。清除历史、锁屏或停用时释放。各屏、CLI 和 MCP 共用这份来源，查询只返回序号、类型、推测状态、应用 ID 和名称。 |
| `ShortcutPicker.qml`、`AvatarPicker.qml`、`Avatar.qml` | 搜索、翻页、多选 → 计算增删 → 写入或保留草稿。移除快捷方式可撤销。头像在内置、浏览和预览间切换，解码、保存失败时保留原头像。 |
| `StartMenu.qml`、`Cascade.qml`、`StartNavigation.js` | 打开根菜单后由 `searching` 和分支栈 `levels` 决定搜索、展开和返回。Esc 逐层收起、清空搜索或退出。提供者更新保留根行。键盘选择保持到指针实际移动。 |
| `OverviewSession.qml`、`Expose.qml`、`WindowPreview.qml`、`WorkspacePreview.qml` | `Closed` → `Waiting` → 70 毫秒后 `Cycling`，直接浏览进入 `Browsing`。短按可直接激活。已映射时进入 `Closing`，等表面解除映射后激活一次。取消或重开清除待激活目标，窗口消失时重算选择。 |
| `DesktopIcons.qml`、`DesktopLayout.js`、`DesktopDrop.js` | `gesture` 持有 icon、context、band、activate 或 drag 及原选择。Esc 或锚点消失时恢复选择和焦点，放下时复核目标。小屏临时位移保留手动格位。导入等待标识到齐或 3 秒超时。选择、文件操作和导入结束后才合并保存。 |
| `SettingsWindow.qml`、`ThemeSettings.qml` | 主任务栏按需加载一个独立顶层窗口，用本地化标题关联任务栏与 AT-SPI。菜单和 `desktop.settings` 共用打开、激活和跳页入口。失焦保留页面，最小化或离开工作区暂停可见内容，锁屏隐藏窗口。系统关闭请求、Esc 和关闭按钮共用草稿确认，确认关闭后释放窗口。 |
| `SettingsNavigation.qml`、`SettingsForm.qml` | 选择分类 → 搜索 → 定位、滚动和高亮。窄屏切换导航和内容。规则编辑器首次访问才加载，切页保持草稿。 |
| `RuleEditor.qml`、`RuleList.qml`、`RecordKey.qml`、`SettingsConfirmation.qml` | 按原触发条件定位草稿。`new`、`saved`、`editing`、`stale` 决定能否保存或删除。外部移除后仍能查看和放弃草稿。失焦、隐藏或 Esc 结束录键。离开、重置和卸载使用 `pending` 保存操作及焦点，取消恢复焦点，设备写入期间保护编辑。确认卸载后由独立终端执行已安装入口。 |
| `TouchOperations.qml`、`ThemeSettings.qml`、`TriggerPreview.qml`、`GestureDiagram.qml` | 规则草稿或窗口手势 → `TouchOptions.js` 换算实际滑动方向 → 演示修饰键、按键和指法。切换输入重新播放，移出视区或隐藏时停止，减少动画时显示静态示意。 |
| `SettingsFile.qml`、`LunaPreferences.qml`、`Desktop.qml`、`*Options.js` | 设置对象和快捷方式数组共用 `ReadState`。切换路径进入 Loading，Missing 可创建，Loaded 可编辑，Blocked 保留上次有效值。提交前等待在途读取，值被替换时拒绝旧写入。原子保存失败回读，`writeFailed` 单独记录结果。偏好按旧格式规范化，触控规则修订号使过期事件失效。 |
| `McpSettings.qml`、`BarWidget.qml`、`McpOptions.js` | 默认关闭 → 本机只读 → 分别授予主题和系统写权限。主任务栏每次检查锁屏、偏好加载和授权。主题读写复用设置页的取值范围、桌面排序和原子提交。权限与自定义规则内容不进入工具目录。 |
| `luna mcp --settings`、`luna_installer/mcp*.py` | 客户端启动 stdio 进程 → 协商版本或发现服务 → 列出已授权工具 → 按调用复查当前主题和权限。写入占用安装锁，可核对旧值。系统命令限定参数并回读，超时或结果不符时返回失败。取消阻止排队的调用和过期回复，正在执行的系统写入在锁内收尾。 |
| `LunaDialog.qml`、`LunaScrollBar.qml`、`LunaButton.qml` | 对话框按下标题栏记住起点，拖动时限制偏移。滚动条区分点击翻页、拖动和按住箭头连发，松开或到边界停止。按钮区分默认操作和当前键盘焦点。 |
| `PanelStyle.qml`、`SelectorStyle.qml`、`CalendarStyle.qml`、`NotificationStyle.qml` | 面板出现时发现原生控件，跟随悬停、按下、焦点、展开和选择。列表重建后同步高亮，长通知滚动并在删除后重定位。日历随可用高度收紧。 |
| `CalendarSettings.qml`、`CalendarStyle.qml`、`LunarCalendar.js`、`CalendarSubscription.qml` | 离线计算农历。地区代码与私有 URL 分开持久化。保存经标准输入传输。idle → saving → idle 或 failed，5 秒到期进入 stopping，等进程结束才能重试。切换订阅时 `retiring` 只记录旧缓存文件名。中断后再次读日历或保存时根据已发布的地址决定保留或清理旧缓存。 |
| `CalendarRequest.qml`、`luna_calendar.py`、`holiday_feeds.py` | idle → waiting → running → settled。查询变更替换工作进程，关闭或锁屏取消。先返回缓存，每次 loading 后重置 18 秒期限。`feed_status` 根据保存和检查时间区分刷新、失败、过期、空和有效。写入前在锁内重查订阅和新旧缓存。分批返回时剔除已取消的私人订阅。年度重复按月份、月日和星期筛选，按有效日期计数，合并可见范围内的跨日事件。 |
| `TrayButton.qml`、`TipWindow.qml`、`SelectionFade.qml`、`SystemSounds.qml` | 托盘展开、延迟提示、淡出随移入移出及锁屏取消。窗口、通知和电池事件触发声音，受主实例、静音和事件开关约束。 |

## 运行中的服务与设备

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `CommandProcess.qml`、`PythonStream.qml`、`PythonHelper.js` | 单次命令按是否收到 started 区分启动失败和退出，统一发送一次 completed。输入源、线缆和采样的常驻进程按行传 JSON。加载器持有进程，启动失败或退出时清除在途请求，5 秒后重试。 |
| `InputSources.qml`、`input_sources.py`、`input_context.py` | 停用、编辑、监听由配置和编辑器归属决定。快捷键组变化及服务重建使旧编号失效。焦点稳定后按应用、网站、输入框及记忆选源。`Session.switch` 最多主动尝试三次，缺少输入上下文时等待通知。切换目标或手动选择会取代旧请求，失败保留记忆。 |
| `OpenLogi.qml`、`openlogi.py` | `worker.request` 在启动前占用操作，携带草稿即写入。读取 → 可用、扫描或离线 → 编辑 → 身份和原值校验 → 写入 → 回读。编辑期间暂停刷新。扫描中断保存后只重读同一设备，启动失败释放请求。 |
| `OpenLogiDesktop.qml`、`capture/Logitech.qml`、`capture/logitech.cpp` | 进入罗技设备页 → `openlogi.py` 检查宿主服务和依赖 → 私有 Xvfb → 内嵌 `openlogi-desktop`。客户端管理设备、外观资源、子窗口和保存，原服务负责硬件。按 XDamage 更新画面，焦点内转发输入。切页、锁屏或重载时关闭客户端和显示，等旧进程退出后再启动。启动超时、单实例冲突或缺少依赖时可重试或切到快捷设置。 |
| `CablePeek.qml`、`CableInfo.js`、`cablepeek.py` | `popup` 同时持有模式 empty、devices 或 edge 及端口标识。热插拔、充电协商、悬停和常驻偏好决定显隐。隐藏且协商结束后由设备和网络两路 Netlink 事件唤醒，缺少订阅时轮询。显示时立即扫描并逐秒刷新。`eject.mount` 防止重复弹出，执行前复核挂载，关闭后丢弃迟到提示。 |
| `ResourceSampler.qml`、`resource_monitor.py`、`ResourceStats.js` | 任务栏、设置预览、桌面组件和查看器均无可见需求时释放采样进程。基础、GPU 和详情请求共用一个进程，一次只等待一个响应。查看器回传上次采样时间，匹配后按上一张表的行号复用字段完全相同的进程。首次、重连、切换模式或时间不匹配时发送全表。计数器回绕或设备更换重建基线，修改采样间隔设置清空历史。Intel 引擎每次采样先读取各描述符当前的设备和 DRM 客户端编号，再去重计算负载。描述符复用为新客户端时单独建立基线，主描述符关闭后使用同客户端的备用描述符，所有 Intel 设备移除或停止 GPU 采样后释放计数器基线。 |
| `ResourceMonitor.qml`、`ResourcePreview.qml` | 悬停半秒显示只读分区预览。任一屏幕显示预览时向主任务栏请求 GPU 读数，移出、按下或锁屏时关闭。单击执行已保存的应用动作，连续双击只执行一次。 |
| `ResourceViewer.qml`、`ResourceSnapshot.qml`、`ResourceProcesses.qml`、`ResourceInspector.qml` | live → paused → resuming，等下一份详情或采样中断再解除冻结。暂停、最小化、离开所在普通工作区或输出休眠时停止进程详情，保留查看器的历史时长，其他可见入口仍按需采样。排序后按进程身份匹配行和详情，失效目标解除选择。 |
| `ResourceProcessActions.qml`、`resource_monitor.py` | 选中后延迟读取命令行。提示框和请求携带 PID 与启动时刻，切换目标或冻结使旧确认失效。3.5 秒超时后等进程退出再释放请求。采样脚本通过固定进程句柄核对身份和权限。 |
| `updates.cpp`、`terminal.cpp`、`control/actions.py` | 软件包命令独占 PTY。方向键和 Home、End 跟随终端光标模式，CAN 或 SUB 取消未完成的历史输出转义序列。键盘、输入法、粘贴与已确认的 `packages.input` 共用写入队列，可写时续写。仅子进程输出进入历史。`packages.terminal` 经会话总线读取末尾 8192 个 UTF-16 单元及版本。命令更换、已接受的输入或输出使旧版本失效，同步写入失败保留原版本，进程结束后关闭输入并丢弃待写数据。 |
| `UpdateStatus.qml`、`updates.py`、`packages.py` | 读取本次会话的报告 → 校验来源和版本行 → 计算下轮时间。间隔为零停用定时检查，损坏报告清空计数。各渠道和 Flatpak 各安装范围独立报告错误，保留成功结果。Pacman 在本轮临时数据库内批量读取目标包，按包名和版本匹配。可选的 details 与 items 逐行对应。旧报告或元数据查询失败时仍显示版本变化。CLI 和 MCP 用 `packages.updates` 的 details 布尔参数选择具名记录。 |
| `Desktop.qml`、`Wallpaper.qml`、`wallpaper/identify`、`wallpaper/Scene.qml` | 切换进行中只排队最新选择。`probe.phase` 从 idle 经 queued、identifying 到 settling。同路径换图也让旧结果失效。恢复可见后再显示匹配的场景。电源、图形能力、减少动画、遮挡、全屏及输出休眠控制时钟。离线生成见 `tools/wallpaper/`。 |
| `luna cua --print-config`、`luna_installer/cua.py` | 匹配唯一 Hyprland 会话并核对主题、锁屏、驱动清单 → 输出官方程序路径、`mcp --direct` 参数与进程级 Wayland 开关后退出。保留 mise 的 `latest/bin` 或 `global/bin` 入口。默认在支持时附加 `--legacy-mcp` 以列出独立工具。清单同时声明 `--legacy-mcp` 和 `--pid` 时，XP 的 `--live` 选项使用原生分组工具。客户端继承登录环境并直接持有 MCP 连接。 |
| `luna cua --input on/auto/off`、`luna.lua` | 默认关闭。手动模式使用已加载的插件，自动模式按 Hyprland 会话签名授权。持安装锁检查 ABI、插件状态和现有配置，在安装记录目录写入 `cua-input.json`，重载并验证 v3 通道。停用时先写入关闭状态，确认后删除，失败可重试。切离 XP 撤销输入，插件负责锁屏拒绝与虚拟设备，模块随合成器退出。 |
| `luna cua --qt-keys auto/xp/off`、`cua_qt.py`、`qt_keys.cpp` | 在 `xp-key-check` 工作区以临时名单验证真实 Cua 后台按键顺序与前台状态。保存驱动、合成器、辅助程序和 Qt 库的身份，变化后重测。窗口事件合并后在安装锁内复查。仅安装记录摘要匹配的文件管理器允许同时链接可选的 WebEngine。 |
| `cua_apps.py`、`lifecycle.py` | 只维护应用名单中带本次标记的路径。原内容与待写路径先记入安装目录，原子替换后提交，保留用户编辑和删项。主题切换、升级、回滚、关闭输入与卸载撤销受管行。事务完成后按偏好复查，避免同步钩子重复获取安装锁。 |
| `luna_installer/cua_plugin.py`、用户钩子 `zz-omarchy-xp-cua` | `post-update`、`post-boot` 和 `theme-set` 仅在 XP 启用时按首次安装记录补回丢失的 Lua 文件，保留用户编辑。更新后修复还要核对运行进程及其映射库，兼容时重载并复核本会话授权的 v3 输入。自动模式在更新后按需预编译。登录和切回 XP 时先尝试发行版加载器，缺少可用模块时以 SHA-256 校验的官方源码构建。缓存按软件包版本、Hyprland 可执行文件、版本头和源码区分。运行中的程序或库已被替换时推迟到新会话加载。保留先前构建和自动恢复偏好供失败后重试。卸载按安装记录撤销钩子，清理私有缓存。 |
| `luna computer-use --print-config`、`--status`、`computer_use.py` | 按显式路径、mise 稳定入口、PATH 发现两端。状态报告分开显示清单版本、Live 支持和 v3 输入就绪状态。客户端直连官方程序。Cua 子进程启用 GTK、Qt 无障碍。Linux 端使用原生 Hyprland 后台选项和访客浏览器的 DevTools 路径。查询状态时用同一环境运行其只读 `doctor`。`linux_pointer_routes` 列出绝对指针或同时支持指针和屏幕流的门户，探测失败返回 `null`。自动发现缺一端时报告原因并保留可用配置。 |
| `--windows --cua-live` | 将 Cua 屏幕窗口列表按 PID 和窗口 ID 与 Hyprland 快照匹配，给出 `cua_live_candidate`。Qt 名单状态匹配时用 `xp_qt_listed` 标记对应进程。 |
| `--print-config --cua-live` | 同一份驱动清单生成独立工具 `cua` 和分组工具 `cua-live`，显式请求的能力缺失则拒绝输出。已有浏览器授权仅按需传给 `cua`。Live 按可见 PID 选取窗口，单次 `view` 绑定动作，窗口变化或步骤中断后复核结果，`stop` 释放观察。会话、预览和动作由 Cua 管理。 |
| `--app`、`--terminal`、`--browser` 和 `luna.lua` | 普通应用首窗用 Hyprland 启动规则，专用 Ghostty 和浏览器用独立应用 ID，默认静默放入 `xp-agent`。`--on-screen --app` 仅请求首窗浮动、禁止初始聚焦。每个终端拥有私有 tmux 套接字，退出时保留存活服务。访客浏览器独占运行目录和随机回环端口，进程结束后校验目录身份再清理。XP 安装、恢复和系统设置共用 `theme_environment`。有访客会话时仅为这次切换临时调整浏览器的策略刷新命令，按两套配置的活动套接字投递，退出后清理。Omarchy 负责写入浏览器策略。 |
| `computer_windows.py` | 读取活动窗口、各显示器的逻辑工作区与指针。`on_active_workspace` 对比窗口工作区与所属显示器当前工作区，Live 的 `apps` 确认可见性。按 Hyprland 地址和 PID 唯一定位，校验浮动状态和边界，在合成器回调再次验证目标和焦点。执行单次移动或调整尺寸后限时回读。 |
| `skills/omarchy-xp`、`skills/omarchy-xp-computer-use`、`install --agent-skill` | 技能随主题发布。可选的 `~/.agents/skills` 注册目录纳入同一安装事务，后续更新沿用受管根目录，冲突、升级失败、回滚和卸载均走原有安装记录。 |
| `luna cua` 受监管入口 | 可选的子进程复用同一驱动探测。转发输入前检查 Shell 和合成器，空闲或阻塞时每秒复查主题与合成器锁。会话失效、切出、卸载或断连时结束本次进程，重连重新探测。登录和切回 XP 恢复输入与 Qt 名单时，Shell IPC 暂时无响应可等待 8 秒，每次检查主题和合成器。任一端锁定即停止。 |

## 窗口管理

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `LunaScrollInput.qml`、`capture/Scroll.qml`、`capture/capture.cpp` | Luna 滚动条所附视图、级联菜单和通知区按 Qt Quick 行距换算双指纵向位移。手势内累计小数像素，开始和结束时清零。 |
| `luna.lua`、`Desktop.qml`、`capture/scroll.cpp`、`capture/scroll.hpp` | Hyprland 与桌面启动入口追加 Qt 插件路径和通用插件名。Qt 6 Wayland 插件在手势开始时检查主题开关，仅为标准 Qt Quick 视图换算符合原始轴比例的纵向更新。已挂载本地过滤器的视图跳过通用过滤器。配置卸载时恢复仍由主题管理的环境值。 |
| `luna.lua`、`workspaces.lua` | 配置载入按版本选择原生装饰或 Hyprbars，卸载恢复环境并取消总览。工作区重排先验证槽位、借用空编号、轮转，再重标最小化窗口。编号失败逆序恢复。 |
| `frame/frame.cpp`、`frame/decoration.hpp`、`frame/animation.hpp` | `DecorationMode` 记录装饰协商。映射、浮动及全屏决定 Hidden、Normal 或 Maximized。`WindowAnchor.js` 记录触发来源，`k1/qt/zoom.hpp` 用同一进度把真实窗口帧与装饰等比投影到目标。最小化与还原跟随当前任务按钮。找不到有效来源和任务按钮时直接进入最终状态。反向操作继承当前矩形，结束、取消或销毁时释放资源。菜单关闭等 Shell 和图层确认再恢复焦点。 |
| `frame/frame.cpp`、`frame/windowActions.hpp`、`frame/gestures.hpp` | 同工作区各窗口独立保留 Hyprland 最大化模式。任务栏切换同步焦点、层级和输入，滚动布局保留各列宽度。打开和移入窗口后按布局结果恢复被自动解除的最大化状态。CLI 和 MCP 的 `windows.action` 复核目标地址、PID 和最大化状态。 |
| `frame/pointer.hpp` | `FrameGrab::Phase` 从 Idle 到 Pressed、Dragging 或 MenuDrag，按 Commit 或 Cancel 结束。菜单移动或缩放可撤销并恢复相邻分隔线。首指确定接收方，多指取消按钮，长按打开菜单，设备移除清空接触序列。 |
| `FrameControls.qml`、`MenuBackdrop.qml` | 接收窗口或任务按钮事件后，按输出、窗口地址和操作能力生成菜单。标题图标首击显示菜单，双击关闭窗口。键盘触发移动和缩放等待松键，目标销毁或锁屏清空待执行操作。 |
| `HotCornerSettings.qml`、`TouchpadSettings.qml`、`luna.lua`、`frame/pointer.hpp` | 角落命中计时，移出取消，触发后等待移出。触摸板只下发显式覆盖值，按设备能力校验，设备热插拔和设置重置后重新应用。 |
| `FrameControls.qml`、`SnapPicker.qml`、`frame/pointer.hpp`、`frame/touch.hpp` | `SnapMode` 从 Hidden 经 Waiting 进入 Hover，显式打开进入 Explicit。悬停保留客户窗口焦点，右键或长按允许键盘选择。取消、目标销毁和锁屏清理选区、按键和计时。 |
| `frame/gestures.hpp`、`frame/snap.hpp`、`frame/windowActions.hpp` | 边缘候选 → 预览 → 松开提交或取消。`GestureInput` 分别记录来源和目标 Window、TaskButton、EmptyBar 或 None。取消清除目标，连续触摸保留来源至抬指。分隔线受相邻窗口尺寸约束，撤销恢复原位置及平铺状态。 |
| `frame/recognition.hpp`、`frame/input.hpp`、`frame/touch.hpp` | `GestureStream` 从 Idle 进入 Deciding，匹配进入 Captured，否则 Forwarding。长按直接捕获，达到时限并抬指才执行。取消、超时或焦点变化使活动手势进入 Cancelled，滚动等两个轴都停止。`Taps` 按物理键计数，最后一个修饰键抬起后判定单击或双击。 |

## 我的电脑与工具

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `DesktopLocations.qml`、`main.cpp`、`desktop.cpp`、`localsend.cpp` | FileManager1 按本地路径分组，注册文件消失时释放服务。主桌面监听进程独自使用离屏平台，登录时检查 LocalSend 会话总线名称，进程退出后延迟复查并启动图形接收进程。主题钩子和文件窗口共用同一服务。暂停时保留总线名称，撤销受管桌面入口后退出接收。 |
| `commands.cpp`、`Explorer::keyPressEvent` | 后台文件视图在处理方向键前匹配本窗口已启用的动作。子控件未消费的快捷键交给当前窗口的绑定。编辑器、弹出层、模态窗口和前台仍由 Qt 分派。 |
| `skin.cpp`、`navigation.cpp` | 启动时为使用 Qt 默认 QWidget 接口的独立主窗口提供 Window 角色。AT-SPI 读取当前窗口标题，Cua 据此匹配同一进程的 Hyprland 窗口。同进程重名时匹配仍有歧义。工厂随进程退出释放。 |
| `toolbar.cpp`、`navigation.cpp`、`addressedit.cpp`、`sidebar.cpp` | 标签页打开、切换、关闭、恢复。各页保存历史、选择、滚动、筛选和视图。面包屑和可编辑路径互换。侧栏切换收藏、目录树和搜索。 |
| `filepane.cpp`、`explorer.cpp` | 单视图、逐级分栏和 2–64 个分屏窗格共用活动窗格的导航与文件命令。分栏保留祖先路径，进入子目录时更新右侧列。分屏按每行数量组织，F6 在实际窗格间切换。图形入口与 `files.open` 复用布局选择，传入的临时视图仅用于本次打开。待选路径随标签页历史保存。属性请求在首轮扫描完成时仅处理命中的原路径。跨窗格操作和撤销按实际完成的项目刷新相关搜索，已停止的搜索保持停止。 |
| `remotedrives.cpp`、`sidebar.cpp` | 选择协议 → 校验地址 → 异步挂载或取消 → 核验本地路径 → 刷新侧栏。GVfs 管理连接，S3 复用已配置的 rclone 远端。断开前重新核验挂载身份。 |
| `files/integration.py`、`fileportal.cpp`、`filechooser.cpp` | XDG 门户请求分别持有模式 Open、Save 或 SaveFiles。历史栈顶是当前目录，后退验证可访问后出栈。完成、取消或调用方离开时取消扫描，创建目录和替换确认回调须核对窗口与当前目录，覆盖前再核对文件身份。 |
| `reorderbuttons.cpp`、`commands.cpp` | 按下 → 越阈值 → 插入预览 → 重排或取消。保存收藏前核对外部列表，避免覆盖另一窗口的调整。 |
| `scanjob.h`、`explorer.cpp`、`catalog.cpp` | 浏览或搜索 → 增量进度 → 结果、取消或替换。新的扫描接管界面，旧回调失效。编辑和文件操作期间推迟刷新。筛选、排序和各视图共享选择。 |
| `commands.cpp`、`operations.cpp`、`fileprogress.cpp` | 剪贴板、拖放或命令 → 核对目标 → 处理冲突 → 运行、暂停、取消或完成。部分完成也记录撤销项。位置版本和文件身份约束异步回写、替换、回收和撤销。 |
| `privacy.cpp`、`desktop.cpp` | 工具栏、菜单、桌面与 `--privacy` 共用入口。按选中路径、扩展名和保险库标记选择操作。总面板只探测程序，执行具体功能时按需安装。保险库和卷的添加操作共用 `Files::MountedDestination`，在处理重名和复制期间持有挂载目录，复核来源身份。 |
| `age.cpp` | `--age` 或文件动作 → 选择输入和密钥 → 专用终端交互。文件夹通过 TAR 管道送入 age。子进程和归档写入都成功后独占保存，取消或失败清理当前临时文件。批量操作保留已完成项。 |
| `cryptomator_panel.cpp`、`cryptomator.cpp` | `--cryptomator` 或保险库动作 → 运行时目录加锁 → 创建或解锁 → 校验进程与挂载 → 打开或复制。独立进程通过标准输入接收口令。运行时记录供其他窗口识别和锁定。FUSE 正常卸载失败时保留会话供重试，GIO 和 WebDAV 由 CLI 收尾。 |
| `veracrypt_panel.cpp`、`veracrypt.cpp` | 桌面、资源管理器与 `--veracrypt` 共用控制面板。查询挂载列表（8 秒超时）→ 选择已有卷或在同目录暂存新卷 → VeraCrypt 交互 → 重新查询。新卷按大小核验后独占发布，失败或取消清理暂存。核对挂载点、设备与写权限后打开或复制，复制期间持有目录描述符并复查源文件身份。 |
| `scanjob.h`、`filepane.cpp`、`catalog.cpp` | `FilePane::ScanPhase` 从 Ready 到 Scanning，成功回 Ready，停止经 Stopping 到 Stopped。替换扫描使旧 watcher 失效。编辑或文件操作期间推迟刷新，已停止的搜索等待用户重新发起。筛选、排序和各视图共享选择。 |
| `app_properties.cpp`、`desktop.cpp` | 解析启动器、包和位置，目录属性异步累计。回收站支持恢复和永久删除，清空前确认并复核对象。 |
| `archive_dialog.cpp`、`archives.cpp`、`seven.cpp` | `ListingPhase` 从 Reading 到 Locked、Failed 或 Ready，密码重试或刷新重新读取。`savedExpansion` 在筛选或重读期间保留展开项。创建、编辑、解压和测试按 `ArchivePhase` 报告进度。冲突、取消、分卷和源文件变化各有退出路径。 |
| `preview.cpp`、`pictures.cpp`、`documents.cpp`、`skin.cpp` | 解码按当前选择发布，丢弃旧结果。枚举期间 `queuedSteps` 累计翻页，`manualScale` 为空表示自适应。播放、暂停、定位、幻灯片、缩放和旋转随目标变化复位。 |
| `diskusage.cpp`、`disktree.cpp`、`treemap.cpp` | `ScanIntent` 区分 Refresh、ChangeRoot 和 Superseded。替换或失败保留上一快照。缩放、筛选、标记后复核挂载边界、硬链接、受保护目录及身份。删除后重扫。 |
| `conversion_dialog.cpp`、`conversion.cpp` | 工具栏、工具菜单、右键和图片预览共用批次窗口。按类型设置目标 → 检查组件 → 后台逐项处理 → 验证输出 → 同目录无覆盖发布或交给上传。格式转换跳过同格式和不支持的项目，沿用原名并更换扩展名。体积压缩添加 `-compressed`，PDF 分页生成 `-pages` 目录。取消、超时或失败清理当前暂存目录，保留已发布项。 |
| `conversion_dialog.cpp`、`image_host.cpp`、`upload.mjs` | 图床上传复用体积压缩和格式转换的控件与处理引擎。每项按目标和参数直接上传或一次生成临时副本 → 校验成功后上传 → 确认链接并释放副本。仅转换且格式相同时直传，同时压缩时仍编码。转换失败或不支持时跳过上传。每批复用回环服务或单个按需引擎，重试跳过已有链接，取消时中止请求并释放进程。按列表顺序复制成功链接，全失败时保留剪贴板。密钥随窗口释放。 |
| `components.cpp`、`mole.cpp`、`terminal.cpp` | 检查依赖并按需安装。报告可取消，交互任务启动 PTY → 读写与滚动 → 排空输出 → 结束。跨块保留字符和转义序列。 |
| `package_browser.cpp`、`updates.cpp` | 已安装、更新和发现各有 `ListState`。更新详情显示检查报告的版本或提交号，操作仍用安装清单中的版本核对目标。在线 `Search` 持有关键词、渠道和结果。仅时间戳变化保留依赖树。`CheckState` 分 Idle、Running、Superseded、Failed。安装使旧检查过期，等两者都结束后再查。 |
| `clamav*.cpp` | 服务状态独立于 `ReportPhase`，Reading 时再刷新只排入一次 RefreshQueued。扫描 Idle → Scanning → 完成或 Stopping，结束撤销旧停止期限。按检测项身份隔离、忽略、删除或恢复。 |
| `virustotal.cpp` | `preparing` 持有快照和确认。`Step` 区分 Lookup、UploadUrl、Upload、Analysis。请求或轮询期间保持忙碌。取消撤销待确认结果，已提交分析可通过记录的 ID 恢复。 |
| `mihomo*.cpp` | `connected` 表示连接有效，`pending` 持有请求，`ready()` 统一判断可操作性。切换目标终止旧请求，验证失败断开。选择代理、测延迟、编辑和应用设置后核对目标再回读。 |
| `tailscale*.cpp` | `SettingsPage` 记录待打开页面，失败清空。`Interruption` 区分主动取消与超时。前台命令和状态轮询分别完成，写入前核对设备和账户。 |
| `syncthing.cpp` | `ServiceState` 分 Offline、Starting、StartTimedOut、Online。独立探测回环服务及证书，隐藏取消探测，重新显示时复查。加载官方 GUI，目标变化时销毁独立 WebEngine 会话，浏览器可接管显示。 |
| `localsend.cpp`、`localsend_profile.cpp` | 在用户私有目录生成并校验证书和私钥。发现广播、v1/v2 info、register 和双向 TLS 共用证书指纹。多播提示 → 注册核验 → 更新在线状态和已收藏的地址。过期设备离线，收藏保留。网络设置生效失败时恢复原配置与监听。 |
| `localsend_panel.cpp`、`send.cpp` | 收发、历史和设置共用服务。选择文件、文件夹、文本或剪贴板 → 异步枚举和可选校验 → 逐台邀请、PIN、按对端接受项上传。取消时中止请求并忽略过期结果。 |
| `receive.cpp`、`localsend_web.cpp`、`localsend.html` | 校验 PIN 和对端证书 → 独立接收窗口。收藏快速保存以 TLS 客户端证书为准，直接进入进度页。目录或空间检查失败时转回人工选择。校验令牌、路径、长度和摘要 → 临时文件按同名编号发布 → 记录历史并显示结果。自动关闭计时器绑定本次窗口。拒绝、断开、超时或取消释放未完成项。链接分享仅在窗口打开期间提供页面和按地址授权的下载会话。 |

## 按行为定位回归测试

| 修改入口 | 先覆盖的转换 | 测试入口 |
| --- | --- | --- |
| 安装与恢复 | 旧记录、分步中断、损坏备份、回滚重试、版本变更 | [安装](tests/test_installation.py) · [诊断](tests/test_diagnostics.py) · [更新](tests/test_release.py) |
| 主题集成 | 切出重入、恢复期间用户改选、旧进程迟到 | [桌面](alextjy.luna/tests/desktop_integration_tests.py) · [文件关联](alextjy.luna/files/tests/integration_tests.py) |
| 设置和设备 | 配置换路径、写入失败、服务重启、旧报告、录键失焦 | [设置进程](alextjy.luna/tests/settings_process_tests.py) · [输入界面](alextjy.luna/tests/input_ui_tests.py) · [输入策略](alextjy.luna/tests/input_tests.py) |
| 手势和总览 | 草稿冲突、抬指、取消、映射交接 | [编辑器](alextjy.luna/tests/tst_rule_editor.qml) · [窗口手势](alextjy.luna/tests/tst_window_touch.qml) · [识别](alextjy.luna/frame/tests/snap.cpp) · [总览](alextjy.luna/tests/tst_task_model.qml) |
| 工作区最大化 | 用 PySide6 在已加载窗框、单输出且无窗口的隔离嵌套 Hyprland 中验证滚动列、浮动几何、跨区移入、最小化、全屏和关闭 | [原生窗口](alextjy.luna/frame/tests/maximize.py) · [操作结果校验](tests/test_control.py) |
| 桌面与壁纸 | 框选、目标消失、剪贴板变化、缩略图失效、监视交接 | [真实进程](alextjy.luna/tests/desktop_process_tests.py) · [拖放](alextjy.luna/tests/tst_desktop_actions.qml) |
| 日历与资源 | 订阅替换、缓存过期、暂停恢复、PID 复用 | [订阅](alextjy.luna/tests/calendar_process_tests.py) · [缓存](alextjy.luna/tests/calendar_tests.py) · [快照](alextjy.luna/tests/tst_resources.qml) · [进程身份](alextjy.luna/tests/resource_tests.py) |
| 文件与工具 | 搜索替换、确认失效、暂停后取消、传输重试、服务超时 | [文件管理器](alextjy.luna/files/tests/explorer_tests.cpp) · [文件选择器](alextjy.luna/files/tests/filechooser_tests.cpp) · [工具](alextjy.luna/files/tests/tools_tests.cpp) |
| `appimage_dialog.cpp`、`appimage_options.py` | 新装读取所选文件并载入通用预设，编辑读取当前配置、桌面快捷方式和登录启动状态。重新应用预设只覆盖草稿中对应的字段。确认 → 校验私有临时文件 → 经软件包管理器提交。成功后按需原子写入 `$XDG_CONFIG_HOME/omarchy/luna-appimage-preset.json`，仅复用桌面快捷方式、终端模式、更新方式和明确选择的启动参数及环境变量。 |
| `appimages.py` 配置修改 | 更新锁内核对应用版本、记录身份、受管文件和名称冲突 → 在暂存目录重建启动器 → 交换目录并同步登录启动链接，失败时换回。安装标识沿用原目录名，改名保留桌面条目 ID 和列表选择。更新菜单链接时间通知 Shell 重读，图标文件名随内容变化。 |
| `appimages.py`、`appimage_updates.py`、`seven.cpp` | 在 Omarchy 更新锁内复制并复核文件身份，读取 ELF 或 ISO 更新信息。SquashFS 在子进程中按需读取桌面条目和 PNG。安装记录持有应用配置，旧记录采用默认值。开始菜单和可选的登录启动项指向受管目录，桌面快捷方式由主任务栏调用桌面服务维护。仅从文件更新时跳过联网，手动安装模式只报告可用更新。线上更新复核当前和目标版本、架构、更新源和摘要。自动安装前复核主题、全局及单应用偏好、电源和锁屏。提交时原子交换目录，失败保留旧版。卸载前核对受管文件，只清理仍指向该应用的入口。 |

## 并行验证

桌面和锁屏分别使用 `alextjy.luna/i18n/` 和 `alextjy.luna/lock/i18n/`，按稳定键维护全部语言词典。原生工具和脚本在 `alextjy.luna/files/i18n/` 和 `alextjy.luna/i18n/cli/` 按英文原文查找各语言译文。面向用户的标签在显示时翻译，保存和传输使用原有标识。新增动态键时补充 `tests/test_i18n.py` 的覆盖范围。

运行 `./tools/check-atspi`，用仓库内隔离的 Sway、Quickshell 和 AT-SPI 总线检查边缘面板、开始菜单、三语设置页、下拉框及滑块动作和数值绑定。跨工作区核对设置窗口、任务按钮、CLI 和 MCP 跳页、关闭确认及锁屏前后的草稿。在查看器暂停后对照 CLI 与 MCP 的历史，恢复后核对进程表。模拟手机读数，交叉验证图形界面、CLI 和 MCP 的配对、取消、核对指纹、切换模式、校准和解绑。需要 Sway、PyGObject 和 Atspi 2.0。改动双 MCP 适配时，另在隔离的 Hyprland 桌面用最新官方发行版核验真实输入、读回、跨工作区焦点、主题切换与卸载，版本选择见 [开发约定](AGENTS.md)。

运行 `./tools/check`。需要本机的 Omarchy、Bubblewrap、Qt 6 测试工具和 README 所列编译依赖。每次运行独占仓库内的临时目录，外部文件系统只读，隔离网络和会话。覆盖安装记录、组件、输入设备、QML、吸附、原生构建和资源管理器 CTest。安装 Xvfb 和 Qt 6 的 `qml` 工具后，另用 `tests/logitech/` 的单实例测试客户端验证内嵌视图的点击、剪贴板、子窗口和重载。

`tst_remote.qml` 覆盖同名窗口、延迟出现的窗口标识、快捷方式撤销、模型未就绪和锁屏。用 `./tools/check-atspi` 比较三语设置页和无头接口。联调时从 Android 首页打开远程桌面，核对切换工作区、还原最小化窗口、抽屉更新、触控和输入，比较 `remote.status` 与手机画面。再验证切页、退后台、重连、锁屏和关闭授权。本次隔离验证使用 Hyprland 0.57.2、Cua Driver 0.84.1 与同版本插件、computer-use-linux 0.7.73、Android 15 模拟器，以及通过 Headscale 0.29.9 注册的两个 Tailscale 1.104.7 Linux 节点。模拟器通过测试 VPN 接入其中一个节点。

随行锁的 `tst_nearby.qml` 覆盖信号和计时，`lock/proximity/test.py` 在私有 D-Bus 模拟 BlueZ 和 logind，覆盖绑定、签名、过期会话、睡眠和重放。设置 `JAVA_HOME` 后直接运行该测试可用 `android/tests/Phone.java` 调用手机端编码器。编译 APK 后，在已启动、无配对设备的独立英文 Android 15 模拟器上运行 `python3 android/tests/bluetooth.py emulator-5554`，核对前台蓝牙开关状态。手机界面使用 `android/res/values*`，按 Android 系统语言选择简中、繁中或英文。实体测试需覆盖口袋、桌下主机、灭屏、失联和重连。

`bash android/build.sh` 同时运行 `ShelfStoreTest` 和 `ShelfClipboardTest`，覆盖清单格式、重名、过期版本、无效文本、导入失败、地址和帧边界。使用同一独立模拟器运行 `python3 android/tests/shelf.py emulator-5554`，交叉验证手机界面、CLI、stdio MCP 和桌面 `shelf.py` 的 Markdown、文件、收藏、分享和权限行为。`tests/test_phone_clipboard.py` 用本地套接字验证配对、身份核对、双向数据和回声过滤。真机联调还需检查 Tailscale 路由、失去前台、锁屏和断连。

调整 Shell 接入时另用隔离桌面验证真实主题切换和卸载。用安装前快照比较文件、链接、主题、壁纸和服务状态。共享清单、翻译或构建列表发生并行修改时，由集成人逐项合并后重跑对应检查。

## 划词工具栏

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `frame/selection.hpp`、`luna.lua` | 按下记录窗口与 PRIMARY 版本 → 松开核对拖选、多击、长按或触控 → 接受同次操作在松开后 300 毫秒内到达的选区。快捷键显式唤出。插件重新加载时，仅在 Wayland 选区来源唯一对应当前窗口时恢复关联。公开事件只带位置、窗口、序号和能力。图层点击直接送往工具栏，剪切和粘贴复核序号、原窗口与键盘焦点。 |
| `BarWidget.qml`、`SelectionBar.qml`、`selection.py` | 主实例合并选区事件，过滤应用，单次检查辅助功能并限时读取主选区。只显示当前请求的操作。失焦、后续输入、超时、锁屏和切换主题取消待处理请求并释放内容。键盘导航只在手动唤出的图层可见时生效。 |
| `SelectionOptions.js`、`SelectionSettings.qml`、`OrderedChecks.qml`、`Settings.js` | GUI、CLI、MCP 共用 `selection.*` 偏好和校验。`local` 登记文件名，`items` 明确启用并排序，移除登记同步清掉对应按钮。网页操作只在用户选择时编码参数并交给浏览器。 |
| `SelectionBar.qml`、`SelectionAction.qml`、`selection_action.py` | `selection.show/list/dismiss/invoke` 经已解锁的主实例执行。调用核对当前可见操作、选区版本和确认，轮询只读本次状态。按钮与无头调用共用 `invoke`。仅触发本地动作时打开并核验目录、文件及权限，按文件描述符启动，标准输入传选文，限时 3 秒，输出最多 64 KiB。成功才写剪贴板。新选区请求、剪贴板更新、焦点或配置变化、锁屏和切换主题撤销在途任务，丢弃过期结果。 |
