# 模块与状态流转

表中记录跨事件、进程或重启保留的状态，以及决定下一步的条件。安装入口和 `luna_installer/` 位于仓库根目录，桌面和窗口模块位于 `alextjy.luna/`，资源管理器位于 `alextjy.luna/files/src/`。

## 安装、切换和卸载

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `install.sh`、`luna update` | 指定版本或查询稳定版 → 获取压缩包与 SHA-256 → 检查目录和版本 → 运行包内安装器。下载和解包在临时目录完成，只有包内入口获取会话锁。离线安装直接运行 `./luna install`。 |
| `diagnostics.py`、`AboutSettings.qml` | 依赖检查与安装预检共用探测逻辑。诊断只输出已知标签、状态、数字和版本。设置页按可见性和语言取消旧请求，读取 JSON 结果，允许复制脱敏文本。 |
| `luna`、`luna_installer/lifecycle.py` | 会话锁串行执行安装、卸载和可选组件操作。无记录 → 准备文件 → 应用 → 已安装 → 撤销 → 无记录。构建结束再查锁屏。准备阶段失败只清理暂存区。应用阶段失败按写入前的清单恢复。旧记录按 `ready` 读取。 |
| `Journal.begin/commit_upgrade` | 首次备份保留到卸载。升级在 `luna-install/upgrade` 单独记录本次起点。提交时合并新增目标，原子写主清单。重启时两个事务 ID 相同表示已提交，可清理升级目录。不同则撤销未完成的升级。 |
| `lifecycle.rollback` | 跨版本提交前保留上一个版本的逆向写入计划和原清单。同版本重装保留回滚记录。回滚前核对文件，写入 `rolling_back` 后还原并切回旧清单。中断时下次启动接续。可选组件独立记录所有权。 |
| `Journal.restore`、`legacy.py` | 原内容、预期内容和当前内容做三方比较。已恢复则跳过，仍属项目则还原或移除，冲突则保留现状并另存原件。子项先于父目录。撤销前核对脚本路径和 shell.json 的实际目标。旧版手工安装须核实发行文件清单及先前主题才可迁移。 |
| `desktop.py`、`luna-bar` | 准备插件、可执行文件、主题和钩子 → 发布 → 应用主题 → 核验布局、窗口装饰和锁屏。更新运行中的任务栏代码时与锁屏共用一次 Shell 重启，避免旧的 QML 缓存继续响应。横向任务栏须通过 `omarchy-shell alextjy.luna ping`。主题钩子取得锁后重读实际主题，处理快速切换。切出时停用集成，重新进入时重新取基线。卸载时沿用用户主动切换到的其他主题。 |
| `layout.py` | 首次启用保存 bar、dock → 布局迁移至 v4 → 保持激活。切出时对照 applied，把用户对每个同名部件实例的修改合回原布局，恢复仍由 Luna 隐藏的 dock。 |
| `icons.py`、`sound.py`、`abc.py`、`files/integration.py` | 各自维护激活记录。图标核对选择时间和渲染完成状态，音效核对 GSettings 和链接，输入法按键恢复 ClassicUI。文件关联选择通用或 Hyprland 专属清单，升级只补新类型，退出时去除受管关联。 |
| `luna-lock`、`lock/Luna*.qml` | 原生锁屏 → 校验并准备本机版本的克隆 → 等待服务可用。热升级重启失败回换前一个目录。输入、验证、指纹、失败和唤醒由原生服务推进，视图同步提示与焦点。 |
| `luna_installer/boot.py`、`boot/` | 检查支持和冲突 → 记录待写文件 → 最后启用启动钩子 → 重建镜像。撤销反序操作。配色匹配且处于启动或进度阶段才显示 Luna，解锁和错误信息交给原生界面。桌面启动遮罩等待 Shell 揭幕或超时。 |
| `luna_installer/components.py`、`files/src/components.cpp` | 可用或缺失 → 确认 → 安装 → 验证。Mole 校验后发布到专用目录。age 与 VeraCrypt 等系统包记录新增项与安装标记，卸载时逐层检查依赖、重装和配置变化。 |
| `luna_installer/cryptomator.py` | 独立探测 CLI 与桌面程序。按架构下载 → 核对 SHA-256、运行时和版本 → 记录文件身份、权限和摘要 → 同文件系统独占发布。卸载时保留已有程序与用户改动。 |

## 桌面与设置

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `ThemeSettings.qml`、`Desktop.qml`、`files/src/language.cpp`、`luna_i18n.py` | 经草稿确认进入 Omarchy 语言选择器。Shell 监听 `OMARCHY_LANGUAGE_FILE` 或用户配置目录的 `omarchy/language`，界面绑定随语言重算。原生常驻进程在没有可见窗口时重载词典与字体，文件替换或删除后重新监听。脚本启动时读一次，卸载后仍可输出结果。 |
| `DesktopShortcuts.js`、`DesktopDrop.js`、`StartNavigation.js` | 分别计算快捷方式次序与撤销、拖放目标与操作、开始菜单键盘移动与激活。对应 QML 入口负责焦点、文件操作和持久化。 |
| `SettingsNavigation.qml`、`SettingsSection.qml`、`ResourceSettings.qml` | 导航维护分类与搜索，分区组件管理页面可见性，资源页绑定预览和选择。主设置页统一提交偏好。 |
| `BarWidget.qml`、`Desktop.qml` | 同一任务栏左侧和托盘实例共享主实例。主实例负责设置、IPC 和采样，输出变化重新选主。桌面在普通、上下文菜单、设置、选择器之间切换。锁屏隐藏表面并保护未完成的编辑。 |
| `StartMenu.qml`、`Cascade.qml`、`ApplicationSearch.js` | 关闭 → 根菜单 → 搜索或子级 → 返回或执行。键盘选中保持到指针移动。异步提供者、分隔符、禁用项和移出延迟共同约束展开。 |
| `TaskModel.js`、`Tasks.qml` | 刷新按窗口标识保序，最小化窗口记住原工作区。按下冻结顺序 → 越过阈值拖动 → 验证并提交或取消。悬停延迟预览，按下、离开、窗口消失时取消。 |
| `Expose.qml`、`WindowPreview.qml`、`WorkspacePreview.qml` | 按住快捷键 → 等待显示 → 工作区和窗口选择 → 接受或取消。短按直接切换，已经映射的总览等表面关闭后激活目标。目标消失时重算选择。 |
| `WindowFeed.qml`、`PreviewWindows.js`、`capture/Feed.qml`、`capture/capture.cpp` | 按稳定标识发现窗口 → 协商会话 → 请求缓冲区 → 收帧 → 定时刷新。同一事件循环内合并多屏预览请求。尺寸变化换缓冲，无法捕获时回退图标，最后一个消费者退出时释放会话和挂起豁免。 |
| `DesktopIcons.qml`、`DesktopLayout.js` | 空闲 → 按住图标、背景或右键 → 框选、拖动、放下或撤销。Esc 恢复选择和焦点。手动布局先保留已有格位，再安放新增项。小屏临时位移保留原位置。导入等候所有标识到齐或超时。 |
| `DesktopFiles.qml`、`DesktopLocations.qml`、`desktop-files` | 监听收藏、桌面、回收站和剪贴板 → 合并刷新 → 发布。文件操作串行，缩略图按批次丢弃旧结果。区分复制、剪切、链接和虚拟快捷方式。 |
| `ShortcutPicker.qml`、`AvatarPicker.qml`、`Avatar.qml` | 搜索、翻页、多选 → 计算增删 → 写入或保留草稿。移除快捷方式可撤销。头像在内置、浏览和预览间切换，解码、保存失败时保留原头像。 |
| `ThemeSettings.qml`、`SettingsNavigation.qml`、`SettingsForm.qml` | 选择分类 → 搜索 → 定位、滚动和高亮。窄屏切换导航和内容。规则编辑器首次访问才加载，切页保持草稿。 |
| `SettingsConfirmation.qml`、`RuleEditor.qml`、`RecordKey.qml` | 规则新增或修改 → 录入 → 检查冲突 → 保存、撤销或丢弃。离开、重置、卸载共用确认流程。取消恢复焦点，设备写入时禁止离开。确认卸载后由独立终端执行已安装入口。 |
| `LunaPreferences.qml`、`*Options.js` | 文件缺失采用默认值，成功读取后规范化旧配置。写入失败重新加载，损坏文件阻止覆盖。规则变化更新触控修订号，过期事件失效。 |
| `LunaDialog.qml`、`LunaScrollBar.qml`、`LunaButton.qml` | 对话框按下标题栏记住起点，拖动时限制偏移。滚动条区分点击翻页、拖动和按住箭头连发，松开或到边界停止。按钮区分默认操作和当前键盘焦点。 |
| `PanelStyle.qml`、`SelectorStyle.qml`、`CalendarStyle.qml`、`NotificationStyle.qml` | 面板出现时发现原生控件，跟随悬停、按下、焦点、展开和选择。列表重建后同步高亮，长通知滚动并在删除后重定位。日历随可用高度收紧。 |
| `TrayButton.qml`、`TipWindow.qml`、`SelectionFade.qml`、`SystemSounds.qml` | 托盘展开、延迟提示、淡出随移入移出及锁屏取消。窗口、通知和电池事件触发声音，受主实例、静音和事件开关约束。 |

## 运行中的服务与设备

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `PythonHelper.js`、`InputSources.qml`、`input_sources.py`、`input_context.py` | 辅助进程按行传 JSON，退出后延迟重启。输入源在停用、编辑、监听间切换。焦点稳定后按应用、网站、输入框及记忆选源，重试前复核活动窗口。 |
| `OpenLogi.qml`、`openlogi.py` | 读取 → 可用、扫描或离线 → 编辑 → 身份和原值校验 → 写入 → 回读。编辑期间暂停刷新，报告冲突或部分失败。 |
| `CablePeek.qml`、`CableInfo.js`、`cablepeek.py` | 初始探测 → 热插拔、充电协商 → 隐藏、临时显示或常驻。悬停和弹出设备时延后关闭，拔出时清理选择，执行前再检查挂载。 |
| `ResourceSampler.qml`、`resource_monitor.py`、`ResourceStats.js` | 按需启动 → 基础、GPU 或详细采样 → 发布。一次只等待一个响应。计数器回绕或设备更换重建基线，采样间隔改变清空历史。 |
| `ResourceViewer.qml`、`ResourceProcesses.qml`、`ResourceInspector.qml` | 实时 ↔ 冻结，任务栏继续基础采样。页面、分组、排序和进程标识决定选择与详情，失效目标解除选择。 |
| `UpdateStatus.qml`、`updates.py`、`packages.py` | 读取本次会话的报告 → 校验来源 → 计算下轮时间。间隔为零停用定时检查，损坏报告清空计数，各渠道独立报告错误。 |
| `Wallpaper.qml`、`wallpaper/identify`、`wallpaper/Scene.qml` | 切图 → 匹配名称和摘要 → 加载 → 动画、暂停或退回静帧。仅处理最新选择。电源、图形能力、减少动画、遮挡、全屏与输出休眠共同控制时钟。离线素材生成在 `tools/wallpaper/`。 |

## 窗口管理

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `luna.lua`、`workspaces.lua` | 配置载入按版本选择原生装饰或 Hyprbars，卸载恢复环境并取消总览。工作区重排先验证槽位、借用空编号、轮转，再重标最小化窗口。编号失败逆序恢复。 |
| `frame/frame.cpp`、`frame/decoration.hpp`、`frame/animation.hpp` | 装饰根据映射、浮动、客户端协商和全屏状态显示。正常、最大化、最小化间切换，动画遮罩随抵达、取消和销毁清理。菜单关闭等待 Shell 和图层确认，再恢复焦点。 |
| `frame/pointer.hpp` | 命中 → 按下 → 拖动或按钮触发。菜单移动或缩放可撤销，恢复几何和相邻分隔线。触屏首指确定接收方，多指取消按钮，长按打开菜单，设备移除清空接触序列。 |
| `FrameControls.qml`、`MenuBackdrop.qml` | 接收窗口或任务按钮事件后，按输出、窗口地址和操作能力生成菜单。标题图标首击显示菜单，双击关闭窗口。键盘触发移动和缩放等待松键，目标销毁或锁屏清空待执行操作。 |
| `frame/gestures.hpp`、`frame/snap.hpp`、`frame/windowActions.hpp` | 边缘候选 → 预览 → 松开提交或取消。保存原位置及平铺状态。分隔线调整受相邻窗口尺寸上限和下限约束。 |
| `frame/input.hpp`、`frame/touch.hpp`、`TouchOperations.qml` | 按设备、应用、修饰键和焦点匹配 → 捕获或转发 → 预览 → 执行或取消。轻点、双击、长按独立计时，取消已捕获的手势后等待抬指。 |

## 我的电脑与工具

| 入口与状态持有者 | 事件和恢复条件 |
| --- | --- |
| `main.cpp`、`desktop.cpp`、`localsend.cpp` | 命令分派窗口、工具、桌面监听或驻留服务。FileManager1 按本地路径分组，注册文件消失时释放服务。接收器随受管桌面入口启停。 |
| `toolbar.cpp`、`navigation.cpp`、`addressedit.cpp`、`sidebar.cpp` | 标签页打开、切换、关闭、恢复。各页保存历史、选择、滚动、筛选和视图。面包屑和可编辑路径互换。侧栏切换收藏、目录树和搜索。 |
| `reorderbuttons.cpp`、`commands.cpp` | 按下 → 越阈值 → 插入预览 → 重排或取消。保存收藏前核对外部列表，避免覆盖另一窗口的调整。 |
| `scanjob.h`、`explorer.cpp`、`catalog.cpp` | 浏览或搜索 → 增量进度 → 结果、取消或替换。新的扫描接管界面，旧回调失效。编辑和文件操作期间推迟刷新。筛选、排序和各视图共享选择。 |
| `commands.cpp`、`operations.cpp`、`fileprogress.cpp` | 剪贴板、拖放或命令 → 核对目标 → 处理冲突 → 运行、暂停、取消或完成。部分完成也记录撤销项。位置版本和文件身份约束异步回写、替换、回收和撤销。 |
| `privacy.cpp`、`desktop.cpp` | 工具栏、菜单、桌面与 `--privacy` 共用入口。按选中路径、扩展名和保险库标记选择操作。总面板只探测程序，执行具体功能时按需安装。保险库和卷的添加操作共用 `Files::MountedDestination`，在处理重名和复制期间持有挂载目录，复核来源身份。 |
| `age.cpp` | `--age` 或文件动作 → 选择输入和密钥 → 专用终端交互。文件夹通过 TAR 管道送入 age。子进程和归档写入都成功后独占保存，取消或失败清理当前临时文件。批量操作保留已完成项。 |
| `cryptomator_panel.cpp`、`cryptomator.cpp` | `--cryptomator` 或保险库动作 → 运行时目录加锁 → 创建或解锁 → 校验进程与挂载 → 打开或复制。独立进程通过标准输入接收口令。运行时记录供其他窗口识别和锁定。FUSE 正常卸载失败时保留会话供重试，GIO 和 WebDAV 由 CLI 收尾。 |
| `veracrypt_panel.cpp`、`veracrypt.cpp` | 桌面、资源管理器与 `--veracrypt` 共用控制面板。查询挂载列表（8 秒超时）→ 选择已有卷或在同目录暂存新卷 → VeraCrypt 交互 → 重新查询。新卷按大小核验后独占发布，失败或取消清理暂存。核对挂载点、设备与写权限后打开或复制，复制期间持有目录描述符并复查源文件身份。 |
| `app_properties.cpp`、`desktop.cpp` | 解析启动器、包和位置，目录属性异步累计。回收站支持恢复和永久删除，清空前确认并复核对象。 |
| `archive_dialog.cpp`、`archives.cpp`、`seven.cpp` | 配置与校验 → 列表或密码重试 → 树加载 → 创建、编辑、解压或测试 → 校验、发布或回滚。冲突、取消、分卷和源文件变化各有退出路径。 |
| `preview.cpp`、`pictures.cpp`、`documents.cpp`、`skin.cpp` | 缩略图、快速查看和图片解码按当前选择发布，过期结果丢弃。播放、暂停、定位、幻灯片、缩放和旋转随目标变化复位。 |
| `diskusage.cpp`、`disktree.cpp`、`treemap.cpp` | 扫描 → 快照 → 缩放、筛选、标记 → 核对删除 → 重扫。挂载边界、硬链接、受保护目录和身份变化限制操作。失败保留上个快照。 |
| `components.cpp`、`mole.cpp`、`terminal.cpp` | 检查依赖并按需安装。报告可取消，交互任务启动 PTY → 读写与滚动 → 排空输出 → 结束。跨块保留字符和转义序列。 |
| `package_browser.cpp`、`updates.cpp` | 已安装、更新和发现各自保存列表。查询须匹配渠道和关键字。检查在空闲、运行、被新操作取代和失败间转换，被取代后等待操作结束再查。 |
| `clamav*.cpp`、`virustotal.cpp` | 服务探测与刷新合并，扫描可中止。检测项按身份执行隔离、忽略、删除或恢复。外部检测先生成文件快照，经确认查询或上传，再轮询、恢复待处理任务或取消。 |
| `mihomo*.cpp` | 连接 → 读取 → 编辑与校验 → 应用 → 回读。请求串行，验证失败断开。选择代理、测延迟、连接和规则列表分别核对目标。 |
| `tailscale*.cpp`、`syncthing.cpp` | 登录可超时或取消，前台命令与状态轮询协调，写入前核对设备和账户。同步清单按设备与文件夹加载，待处理请求结束再刷新。 |
| `send.cpp`、`receive.cpp` | 发现 → 选择 → 邀请 → PIN 或同意 → 传输 → 核对 → 发布。检查对端、令牌、目标和长度。拒绝、断开、超时或取消释放未完成项。 |

## 并行验证

桌面和锁屏分别使用 `alextjy.luna/i18n/` 和 `alextjy.luna/lock/i18n/`，按稳定键维护三语词典。原生工具和脚本在 `alextjy.luna/files/i18n/` 和 `alextjy.luna/i18n/cli/` 按英文原文查找简繁译文。面向用户的标签在显示时翻译，保存和传输使用原有标识。新增动态键时补充 `tests/test_i18n.py` 的覆盖范围。

运行 `./tools/check`。需要本机的 Omarchy、Bubblewrap、Qt 6 测试工具和 README 所列编译依赖。每次运行独占仓库内的临时目录，外部文件系统只读，隔离网络和会话。覆盖安装记录、组件、输入设备、QML、吸附、原生构建和资源管理器 CTest。

调整 Shell 接入时另用隔离桌面验证真实主题切换和卸载。用安装前快照比较文件、链接、主题、壁纸和服务状态。共享清单、翻译或构建列表发生并行修改时，由集成人逐项合并后重跑对应检查。
