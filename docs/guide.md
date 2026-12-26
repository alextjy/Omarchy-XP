# Omarchy XP 使用手册

[中文首页](../README.md) · [English guide](guide.en.md) · [演示视频](media/demo.mp4) · [版本记录](../CHANGELOG.md)

| 任务 | 章节 |
| --- | --- |
| 安装与维护 | [在线安装](#在线安装) · [源码安装](#安装或更新) · [系统与依赖](#系统与依赖) · [诊断与回滚](#诊断与回滚) · [卸载与恢复](#卸载与恢复) |
| 桌面操作 | [快速上手](#快速上手) · [开始菜单与任务栏](#使用) · [主题设置](#主题设置) · [桌面小组件](#桌面小组件) · [显示语言](#显示语言) · [壁纸](#壁纸) |
| 窗口与输入 | [窗口管理](#窗口管理) · [触控操作](#触控操作) · [装饰与动画](#窗口装饰与动画) · [输入法](#输入法自动切换) · [智能 ABC](#fcitx5-智能-abc-皮肤) |
| 文件与应用 | [文件管理器](#xp-文件管理器) · [加密与隐私](#加密与隐私) · [压缩包](#压缩包管理器) · [软件包管理器](#软件包管理器) · [ClamAV](#clamav-控制面板) |
| 监控与连接 | [任务栏读数](#任务栏资源监控) · [资源管理器](#资源管理器) · [网上邻居](#网上邻居) · [宽带连接](#宽带连接) · [罗技设备](#罗技设备) · [线材查看](#线材查看) |
| 外观与声音 | [欢迎屏幕](#xp-欢迎屏幕) · [系统音效](#xp-系统音效) · [鼠标指针](#鼠标指针) · [终端配色](#终端配色) · [颜色和字体](#颜色和字体) |
| 项目资料 | [开发与验证](#开发与验证) · [许可与再分发](#许可与再分发) · [来源](#来源) |

## 安装与卸载

### 在线安装

在已解锁的 Omarchy 4.x 桌面打开终端，用当前用户运行。在线安装需要 curl 和 Python 3.11 以上版本。引导脚本从 GitHub Releases 获取最新稳定版，首次稳定版发布前选择已发布的最高候选版本。脚本按 `SHA256SUMS` 校验源码包的 SHA-256，再在本机编译。

```bash
curl -fsSL https://raw.githubusercontent.com/alextjy/Omarchy-XP/main/install.sh | bash
```

如需先阅读脚本或指定版本，下载后先查看 `install.sh`，再在同一目录执行。以下示例指定旧版并跳过启动镜像更新。

```bash
curl -fsSLo install.sh https://raw.githubusercontent.com/alextjy/Omarchy-XP/main/install.sh
```

```bash
bash install.sh --version 1.6.0-rc.2 --desktop-only
```

`bash install.sh` 的三个安装选项可分别使用，也可组合。`--version` 接受去掉前缀 v 的版本号，`--desktop-only` 暂缓清理旧版 XP 开机画面，`--non-interactive` 让 sudo 跳过密码提示。若需要授权但当前没有有效凭据，命令会失败。缺少依赖时，核对安装器列出的 pacman 命令，补齐后重试。

也可从 [GitHub Releases](https://github.com/alextjy/Omarchy-XP/releases) 下载同一版本的 `omarchy-xp-1.6.0-rc.2.tar.gz` 和 `SHA256SUMS`。把两者放在同一目录，运行 `sha256sum -c SHA256SUMS --ignore-missing`，确认该包校验成功后再解压。校验失败时重新下载这两个文件。离线机器需提前备齐依赖。

### 安装或更新

在已解锁的 Omarchy 会话中，以当前用户身份进入解压后的源码根目录或本地仓库根目录（依赖齐全时可离线安装）。首次安装前请核对[系统与依赖](#系统与依赖)。安装和更新使用同一条命令。

```bash
./luna install
```

脚本先编译文件管理器、窗口装饰和实时预览组件，再切换到 omarchy-xp，启用任务栏、桌面、锁屏及主题切换钩子。首次安装的备份和变更记录保存在 `~/.local/state/omarchy/luna-install/`。更新沿用首次备份，应用失败时退回本次更新前的版本。若操作中断，重新运行命令会先恢复未完成的操作。Hyprland 升级后，重新运行安装命令以匹配本机版本。
脚本先编译资源管理器、窗口装饰和实时预览组件，再切换到 omarchy-xp，启用任务栏、桌面、锁屏及主题切换钩子。首次安装的备份和变更记录保存在 `~/.local/state/omarchy/luna-install/`。更新沿用首次备份，应用失败时退回本次更新前的版本。若操作中断，重新运行命令会先恢复未完成的操作。Omarchy 更新、登录或切回 XP 时，钩子会检查窗口插件并按需重建。若升级替换了正在运行的 Hyprland 或依赖库，请重新登录，再用 `omarchy-xp doctor` 检查。

完成系统登录后直接进入 XP 桌面，Omarchy 自动加载主题、动态壁纸和已保存的电量设置。磁盘解锁、登录验证、系统消息和锁屏沿用 Omarchy 流程。

新安装只部署桌面组件。若安装记录包含旧版 XP 开机画面，升级时会备份并移除仍属 XP 的启动钩子和资源，保留本地修改，再通过 sudo 调用 `omarchy-update-boot-splash` 重建启动镜像。使用 `./luna install --desktop-only` 可暂缓清理。Omarchy 更新启动配色后，旧镜像也会使用原生界面。

### 系统与依赖

- 编译需要支持 C++23 的 GCC、pkg-config、匹配运行版本的 Hyprland 开发文件、libei（libeis-1.0）、GLib（gio-unix-2.0）、CMake 3.21 以上、Make 或 Ninja。资源管理器使用 C++20、Qt 6.8 以上的 Widgets、Concurrent、D-Bus、Network、Multimedia Widgets 和 PDF Widgets，以及 llhttp、libtsm 4.1 以上和 OpenSSL 3 以上。
- 预览组件使用 Qt Quick、Wayland 客户端库、wayland-scanner、wayland-protocols 和 libxcb（Arch 软件包 `qt6-declarative`、`wayland`、`wayland-protocols`、`libxcb`）。Hyprland 提供窗口的 `stableId` 和 `ext-image-copy-capture-v1` 协议。窗口无法提供画面时，预览显示程序图标。内嵌[罗技设备](#罗技设备)页面另需 OpenLogi 和 Xvfb。
- 硬盘列表使用 util-linux 的 `lsblk`。图片格式由 Qt 图像插件提供，WebP 需要 qt6-imageformats。桌面视频缩略图使用 `ffmpegthumbnailer`，缺少该工具时显示视频文件图标。音视频播放需要 Qt Multimedia 后端。同步管理器复用本机 Syncthing，局域网收发由资源管理器内置的 LocalSend 实现。
- 运行需要 Omarchy Shell、Python 3.11 以上和 GNU coreutils。剪贴板使用 wl-clipboard，自定义头像使用 Pillow。压缩包引擎和编解码器随资源管理器离线编译，直接在 `luna-files` 进程内运行。
- 智能 ABC·改随主题提供，使用 Omarchy 的 Fcitx5、Python GObject 绑定和 Arch 的 Rime 引擎。安装器通过 sudo 和 Pacman 补齐缺少的 `fcitx5-rime`、`rime-luna-pinyin` 和 `python-yaml`，桌面安装也包括这些依赖。离线安装前请先备齐。卸载时按[组件恢复规则](#卸载与恢复)处理。

### 诊断与回滚

打开「Omarchy XP 主题设置 → 关于与诊断」查看版本和只读检查结果。点「刷新」重新检查，点「复制结果」复制报告。也可以在终端运行以下命令。报告问题时请附上失败项、版本和复现步骤，分享前检查个人信息。

| 命令 | 用途 |
| --- | --- |
| `omarchy-xp doctor` | 检查当前安装和运行环境 |
| `omarchy-xp doctor --json` | 输出供脚本读取的诊断结果 |
| `omarchy-xp update --check` | 打印可升级版本，已是最新版时打印当前版本。手动检查遇到正在进行的检查或安装时会提示稍后重试。 |
| `omarchy-xp update` | 只安装检测到的更新版本。已是最新时打印当前版本。稳定版保持在稳定渠道 |
| `omarchy-xp update --version 1.6.0-rc.2` | 指定发行版本，可用于重装同版或降级 |
| `omarchy-xp rollback` | 有可用的上次版本时，撤回最近一次更新 |

诊断若提示仍有旧版 XP 开机画面，可从源码目录运行 `./luna install` 清理。上次启动镜像操作中断时，同一命令会先恢复现场。回滚到带开机画面的旧版时会按备份还原并重建镜像。

回滚前会核对上一版的文件清单和备份。若旧版重装记录缺失，或备份已损坏，先运行 `omarchy-xp doctor` 查看安装记录和首次备份的状态。请保留 `~/.local/state/omarchy/luna-install/`，从可信备份恢复缺失的原件后重试。

如果终端找不到 `omarchy-xp`，请重新打开终端并检查`~/.local/bin` 是否在 `PATH` 中。旧版用户也可从源码目录重新运行安装命令。Hyprland 更新后若窗口装饰或预览异常，请确认开发文件与运行版本匹配，再重新编译安装。

### 卸载与恢复

在终端运行 `omarchy-xp uninstall`，或打开「Omarchy XP 主题设置 → 桌面 → 卸载 Omarchy XP…」（Ctrl+F 搜索「卸载」）。确认后，设置页会在独立终端中执行 `~/.config/omarchy/themes/omarchy-xp/luna uninstall`。也可以在源码根目录运行以下命令。

```bash
./luna uninstall
```

卸载会核对受管文件的内容，撤销安装时的改动。当前仍在使用 XP 时，脚本恢复安装前的主题与壁纸。若已切换到其他主题，则沿用用户的选择。用户后来编辑的文件保留在原处，冲突文件的安装前副本另存到 `~/.local/state/omarchy/luna-originals-*`。桌面文件、个人头像和快捷方式由用户保留。

资源管理器按需安装的组件也会登记在安装记录中。卸载时会移除由 Luna 新增、仍保持原安装状态且没有其他程序依赖的软件包。已升级、重装或修改过配置的软件包会保留。Mole、Cryptomator CLI 和桌面版的独立副本逐个文件核对，用户改过的文件留在原处。

若先手工安装过 1.2.0，后来又用旧安装器将 XP 记作原主题，可在首次升级时传入真实的原主题目录名。例如原主题为 Vantablack 时，运行 `./luna install --adopt-legacy vantablack`。迁移会核验旧主题、任务栏和锁屏文件的清单，并使用原主题的壁纸记录。早期未备份的个人设置只能依据仍有的记录恢复。

## 快速上手

| 想做什么 | 从哪里开始 |
| --- | --- |
| 找应用或打开设置 | 按 Super 后输入应用名。右键桌面空白处可打开[主题设置](#主题设置)，按 Ctrl+F 搜索选项 |
| 调整桌面外观 | 在「桌面」页选择[壁纸](#壁纸)、图标大小和排列方式，在「开始菜单和声音」页设置[音效](#xp-系统音效) |
| 切换窗口或分屏 | 按住 Super，再按 Tab 打开窗口总览。查看[窗口管理](#窗口管理)和[触控操作](#触控操作) |
| 管理文件 | 双击「我的电脑」打开[文件管理器](#xp-文件管理器)，可在工具栏打开[压缩包管理器](#压缩包管理器) |
| 排查性能或设备问题 | 单击任务栏右侧的监控读数打开[资源管理器](#资源管理器)。设备设置见[罗技设备](#罗技设备)和[线材查看](#线材查看) |
| 管理网络与软件 | [网上邻居](#网上邻居)管理 Tailscale，[宽带连接](#宽带连接)管理 Mihomo。应用和更新见[软件包管理器](#软件包管理器) |
| 调整输入方式 | 在「触控和输入」中设置[输入法自动切换](#输入法自动切换)和快捷键 |

[首页预览图](../preview.png)截自 Omarchy 4.6.3 和 Hyprland 0.57.2 的隔离会话。图中展开了双栏开始菜单，「我的电脑」正在浏览示例照片。

## 使用

- 单按左、右 Super 键或点击「开始」开关双栏菜单。左侧直接展开 Omarchy 的菜单、应用程序和自定义入口。悬停或单击可逐级展开，方向键和回车键可浏览、选择，Esc 逐层返回。点击菜单顶部或底部的蓝色空白处会收起所有子菜单，保留主菜单。
- 打开开始菜单就能输入应用名。也可在任意一级菜单按 Ctrl+F 搜索。上下键或 Tab 选择结果，回车打开高亮项。按 Esc 清空搜索，再按一次关闭菜单。
- 在开始菜单按 Tab 或 Shift+Tab 可在主菜单、收藏夹、底栏和头像之间切换。Home 和 End 跳到首尾。应用列表过长时，按 Page Up 或 Page Down 翻页，或将鼠标停在列表上下的箭头上滚动。
- 从开始菜单右下方或桌面空白处的右键菜单打开「Omarchy XP 主题设置」。按 Ctrl+F 搜索「电池」「网卡」或「快捷键」等设置，用上下方向键选择结果，回车进入。搜索「网卡」会直接定位到「网络连接」下拉框。小屏幕上点「全部设置」展开导航。
- 按 Ctrl+Tab 切换页面，Ctrl+Shift+Tab 反向切换。按 Tab 移动焦点，方向键微调滑块。按 F4 展开或收起下拉列表，Home 和 End 跳到首尾，回车确认。可拖动标题栏移动窗口，按 Alt+F4 关闭。
- 按 Super+Tab 打开「窗口总览 (Exposé)」并选中下一个窗口。顶部预览各工作区，下方显示窗口实时画面，金色边框标出当前选择。按住 Super 继续按 Tab 循环选择窗口，按 ← 或 → 预览相邻工作区。窗口较多时，用滚轮或 Page Up / Page Down 翻页，Home 和 End 跳到首尾。松开 Super 切换到选中的窗口和工作区，按 Esc 取消。也可以单击顶部工作区，再单击下方窗口。
- 底部任务栏高 36 像素。每组程序前有一个工作区编号按钮，当前工作区编号为金色。鼠标停在编号上可查看该工作区所有窗口的实时缩略图，包括已最小化的窗口。单击编号切换工作区。鼠标停在任务按钮上可实时预览对应窗口。单击后台窗口的任务按钮将它置于前台，单击当前窗口的按钮将它最小化，再次单击即可恢复。鼠标停在点击处。窗口较多时，使用上下箭头或滚轮翻页。
- 指针移出窗口时，标题栏保持亮蓝色，键盘输入继续送到当前窗口。单击其他窗口可切换焦点。单击桌面或任务栏空白处，原窗口的标题栏和边框变为浅蓝色。开始菜单或右键菜单打开时，单击菜单外的窗口会收起菜单并激活该窗口，窗口中的按钮要再点一次才会执行。
- 右键任务按钮或窗口标题栏可打开窗口菜单，选择「还原」「移动」「大小」「窗口分屏」「最小化」「最大化」或「关闭」。触屏上可以长按 Luna 标题栏，松手打开同一菜单。
- 按 Alt+F4 关闭当前接收键盘输入的窗口。开始菜单打开时，快捷键只关闭菜单。启用 Omarchy 默认键位时，Luna 会为尚未绑定的 Alt+F4 补上关闭窗口的操作。
- 进入 XP 主题时使用 Omarchy 的 Original 图标集，桌面、开始菜单和任务栏显示应用自带图标。离开主题时恢复原来的图标集。期间手动更换的图标集会保留。
- 左右拖动任一任务按钮，整组窗口一起移动。把工作区 2 拖到 1 前面，两组交换实际编号。重排只使用途经的已占用编号，已最小化的窗口也会跟随更新恢复位置。
- 单击时钟旁的圆形箭头展开或收起插件和系统托盘，右键可管理固定和隐藏的托盘图标。鼠标离开约一秒后自动收起，操作插件弹窗时保持展开。原 Pocket 分组里的插件也在这里。
- 悬停时钟可查看完整日期和星期。通知在托盘上方弹出，悬停可展开并逐条关闭。展开的通知超出屏幕时，可用滚轮浏览。在通知键盘模式下，上下键选择通知，Delete 关闭当前一条。
- 双击「我的电脑」启动默认文件管理器。回收站会随内容切换空、满图标。右键可打开、浏览、清空、创建快捷方式或查看属性。清空时只删除确认前列出的项目，成功清空后播放 XP 的回收站音效。
- 在桌面右键选择「新建 → 快捷方式」。已添加的应用默认勾选，取消勾选即可移除对应的桌面快捷方式。按 Tab 进入应用列表，用方向键移动，空格键切换勾选。搜索、滚轮或 Page Up / Page Down 翻页时保留选择，点「确定」一次应用全部增删，点「取消」放弃本次更改。应用 ID 保存在 `~/.config/omarchy/luna-shortcuts.json`。
- 右键桌面应用快捷方式可打开、复制、移除或查看属性。也可选中后按 Alt+Enter 查看属性。「常规」页显示安装方式、安装位置和可用的软件包信息，点「查找目标」在「我的电脑」中定位程序。「快捷方式」页显示启动命令、起始位置、备注和启动项文件。
- 桌面启动时自动创建并显示 `~/Desktop`，图片和视频显示缩略图。把本地文件或文件夹拖到桌面可复制进去，同名项自动加序号。双击打开文件或应用。左键拖动空白区域框选，按住 Ctrl 可逐项切换。
- 鼠标停在桌面文件上可查看完整名称、类型、大小和修改时间。单击桌面后，键入文件名前几个字符即可定位，重复按同一个首字母可轮选。Shift+F10 或菜单键打开右键菜单。
- 右键桌面文件可剪切、复制、删除、重命名和查看属性。Ctrl+X 剪切，Ctrl+C 复制，Ctrl+V 粘贴到桌面，也可右键文件夹粘贴。F2 重命名，Alt+Enter 查看属性。按 Delete 删除文件时会先确认，再移入回收站。单独选中应用快捷方式时，Delete 移除快捷方式，Ctrl+Z 撤销上一次移除。
- 首次使用时，「我的电脑」在左上角，回收站在右下角。已有布局会优先采用保存的位置。默认缩放下，图标为 32 像素，自动列宽为 96 像素。行高根据字体为文件名预留两行，从左上角向下逐列排列。在「主题设置 → 桌面 → 桌面图标」中可分别选择图标列数和行数，例如 8 列 × 5 行。「自动」根据屏幕可用空间和图标大小计算。可按名称、大小、类型或修改时间排序，勾选「降序排列」可反向排序。也可右键选择「排列图标」，再次选择同一项可反向排序。
- 「对齐到网格」默认开启，拖放可留下空位。关闭后可按像素摆放。「自动排列」可收拢图标，拖动可调整顺序，关闭后从当前排列继续摆放。屏幕变小时，超出边界的图标会临时移到可见位置，换回大屏后恢复原位。图标超出屏幕时用滚轮横向浏览。
- 按住 Shift 点击可按行连续选择，Ctrl 点击或框选可切换选中状态。多选后拖动任一图标或文件名可整组移动，松手时才吸附到网格，按 Esc 取消拖动。拖到桌面文件夹可移动文件，按住 Ctrl 拖动可复制文件，拖到回收站会先请求确认。
- 复制桌面文件后，在桌面空白处右键选择「粘贴快捷方式」，可一次为多个文件创建快捷方式。也可以按住 Ctrl+Shift 拖动文件，或用右键拖动后选择复制、移动、创建快捷方式或取消。桌面上的快捷方式保存在主题的快捷方式列表里，放入文件夹的快捷方式使用文件系统链接。
- 右键菜单也可隐藏图标或打开 Omarchy 的「关于」页面。选择「刷新」或按 F5 会重新读取桌面，图标会快速闪动一次。开启减少动画后会跳过闪动。要使用「加密与隐私」，请右键选中的文件或文件夹。
- 点击开始菜单头像，从 24 张 Windows XP 内置头像中选择，或浏览本地图片。方向键可切换预览，浏览文件夹时按 Backspace 或 Alt+↑ 返回上一级。点「更改图片」后，开始菜单和 Luna 欢迎屏幕共用 `~/.config/omarchy/luna-avatar`。自定义图片会按中心裁剪后保存副本，原文件可移动。默认使用飞机头像，原先选择 Omarchy 图标的账户也会显示飞机。

## 主题设置

![Luna 主题设置中的壁纸预览、桌面图标布局与分类导航](../settings.png)

主题设置有独立的任务栏按钮。单击桌面、切换窗口或工作区后，点任务按钮或从开始菜单重新打开即可回到原页。资源监控、随手栏、划词工具栏和小组件的设置入口会在同一窗口中切页。点「关闭」、标题栏的 × 或按 Alt+F4 关闭窗口。

「桌面和系统」管理壁纸、图标、头像、开始菜单、声音、通知区域、资源监控、更新和设备。「窗口管理」设置吸附、分屏、双指手势与快捷键。「触控和输入」管理自定义手势、鼠标、键盘规则和输入法。

在「桌面」页点选壁纸缩略图，或按 Tab 进入缩略图列表，用左右方向键选择，按回车应用。调整图标大小、行列数和排序时，上方预览会同步显示桌面布局。

一般设置即时生效。「触控操作」「切换规则」和「输入法快捷键」会保留每一条草稿，切换规则、切换页面或锁屏后仍可继续编辑。带星号的页面和规则有待保存的更改。按 Ctrl+S 或点「保存规则」保存当前一条。罗技设备的「快捷设置」需点「应用」。关闭设置时如有草稿，点「取消」或回到输入框可继续编辑。主题偏好和图标位置保存在 `~/.config/omarchy/luna-settings.json`。

### 随手栏

在「Omarchy XP 主题设置 → 随手栏」选择上、下、左、右边缘和停留时间，勾选要显示的模块并调整顺序。默认在上边缘停留 350 毫秒展开，四角留给触发角。拖放时立即展开。侧边和窄屏使用标签切换，拖到标签可选择目标。

移出后面板自动收回。需要跨窗口整理时点「保持展开」。单击输入框开始编辑，按 **Esc** 或点关闭按钮收回。也可以运行 `omarchy-shell alextjy.luna shelf`，在当前屏幕打开或关闭。

默认位置是 `~/Documents/Luna Shelf`。可输入新路径、浏览目录或将文件夹拖到路径框，然后点「应用」。换目录后加载新位置的内容。切换主题或卸载后，已有文件仍在原位置。

| 模块 | 使用方式 | 保存位置 |
| --- | --- | --- |
| 笔记本 | 点新建按钮创建笔记本，用放大镜按标题查找和切换。拖入文字会追加到当前笔记末尾。 | `Notes/`，每本一个 Markdown 文件，文件名以标题开头，末尾的标识区分同名笔记。 |
| 待办事项 | 输入一项后按回车继续添加，勾选完成。拖入多行文字可以批量添加。 | `Tasks/`，每份清单一个 Markdown 文件，使用 `- [ ]` 和 `- [x]`。 |
| 剪贴板 | 单击复制，点星标收藏，顶部的星标切换到收藏视图。文本和图片下方显示推测的来源应用。历史取自 Omarchy，停用历史服务时可读取当前文本。 | `Clipboard/`，保存手动收藏的片段和拖入的文字。 |
| 临时文件 | 拖入本地文件或目录保存副本，重名自动编号。可以拖回应用，或点文件夹图标打开存放目录。 | `Files/`，拖入文字会生成文本文件，保留到手动移除。 |

「可能来自」依据复制时的窗口和 Omarchy 收录的记录推测。旧记录、划词工具栏排除的应用和无法匹配的复制显示「来源未知」。来源只保留在内存中，锁屏、重启 Shell、关闭剪贴板模块或移除对应历史时清除。收藏文件只保存内容。

笔记和清单会自动保存，收起或切换前立即提交。编辑期间如果其他程序也改了文件，随手栏会将本次编辑另存为新文件。保存失败时，草稿会在当前桌面会话中保留，修复目录后点重试。

### MCP 服务器

1. 右键桌面，打开「Omarchy XP 主题设置 → MCP 服务器」，勾选「启用本机 MCP 访问」。默认关闭，首次开启时只能读取设置。
2. 按需勾选「允许修改 Luna 主题」或「允许修改 Omarchy 系统设置」。这两项权限适用于本机当前用户连接的所有 MCP 客户端。
3. 点页面底部的「复制 JSON 配置」，将其中的 `omarchy-xp` 条目合并到客户端的 `mcpServers` 中。也可以选择 stdio，命令填 `omarchy-xp`，参数填 `mcp` 和 `--settings`。客户端找不到命令时，用复制内容中的绝对路径。

客户端按需启动 `omarchy-xp mcp --settings`，通过标准输入输出通信。关闭访问、锁屏或切离 XP 后，已连接客户端的新调用也会被拒绝。解锁或切回 XP 后恢复原权限。若工具列表仍显示旧权限，重新连接客户端。

| 工具 | 用法 |
| --- | --- |
| `get_theme_settings` | 查询桌面图标、内置壁纸、声音、资源监控、窗口吸附、手势和输入法提示。 |
| `set_theme_setting` | 修改一项主题设置，例如把 `windows.gap` 设为 `8`，或把 `resources.items` 设为 `["cpu", "memory"]`。 |
| `get_omarchy_settings` | 查询已安装主题、语言、字体、图标、显示、工作区、任务栏、Dock、默认应用和电源等。不可用的项目显示为 `null`。 |
| `set_omarchy_setting` | 修改一项系统设置，例如把 `dockPosition` 设为 `"left"`。用 `theme` 切换主题会暂停 MCP 访问，语言切换可能需要在桌面授权。 |

读取时可传入 `key` 查询单项，省略时返回全部可用设置及选项或范围。写入时传入 `key` 和 `value`，可加 `expected` 核对旧值。比如让智能体先读窗口间距，再用 `{"key":"windows.gap","value":8,"expected":0}` 仅在间距仍为 0 时改为 8。成功后返回原值和当前值。工具只接受列出的设置，访问权限由设置页管理。

### 划词工具栏

在支持 Wayland 主选区（PRIMARY）的应用里拖选或双击文字。松开后，工具栏出现在指针附近，键盘焦点留在原窗口。按 Esc、滚动、继续输入、移远指针或点击别处即可收起。主选区和普通剪贴板彼此独立，选中文字后仍可粘贴之前复制的内容。

- **编辑和粘贴**。识别到可编辑区域时可剪切，有文字可粘贴时也会显示粘贴按钮。在输入框内按住鼠标左键半秒再松开，可以单独调出粘贴。终端用 Ctrl+Shift+V 粘贴。开启输入法的长按提示时，长按优先显示输入法。
- **键盘操作**。用键盘选词后按 **Super+Alt+V**，用 Tab、Shift+Tab 或左右键选择，回车或空格执行。也可以把 `omarchy-shell alextjy.luna popclip` 绑定到自己的快捷键。
- **按内容操作**。网址交给浏览器，邮件地址交给邮件应用，本机路径在「我的电脑」中打开所在目录。在设置里还可以启用转大写、转小写或合并为一行后复制。
- **网页操作**。点搜索、翻译或自定义按钮时，浏览器才会把选中文字带到对应网站。搜索引擎可选，Google 翻译的目标语言跟随 Omarchy。自定义地址使用 HTTPS，例如 `https://zh.wikipedia.org/wiki/Special:Search?search={text}`。点「应用」后，按钮会加入工具栏。

点工具栏末尾的设置图标，或在主题设置中搜索 `PopClip`。可以调整按钮顺序、只保留手动唤出，或在排除列表填入应用 ID（可用 `hyprctl -j activewindow` 的 `class` 字段）。识别到密码框、敏感选区或非文本内容时会跳过。文本上限为 64 KiB，网页操作最多处理 2048 个 UTF-16 代码单元。应用能否提供选区和编辑状态取决于它的 Wayland 和辅助功能支持。

#### 开发本地划词操作

以 [unique-lines](../alextjy.luna/examples/selection/unique-lines) 为例，选中三行 `A`、`B`、`A`，点击按钮后剪贴板里会得到两行 `A`、`B`。[word-count](../alextjy.luna/examples/selection/word-count) 则返回按空白分隔的词数。先检查脚本内容，程序会以你的账户权限运行。以下命令从源码根目录复制示例。已安装时也可从 `~/.config/omarchy/themes/omarchy-xp` 执行。

```sh
actions="${XDG_CONFIG_HOME:-$HOME/.config}/omarchy/luna-actions"
mkdir -p -m 700 "$actions"
install -m 700 alextjy.luna/examples/selection/unique-lines "$actions/unique-lines"
```

1. 打开「主题设置 → 划词工具栏 → 本地操作」，输入 `unique-lines` 并点「应用」。最多登记 8 个文件名，用逗号分隔。文件名长 1–32 个字符，以英文字母或数字开头，后续还可用 `-` 和 `_`。目录和文件都须归当前用户所有，禁止组和其他用户写入，且须为真实目录和普通可执行文件。
2. 在「工具栏操作」勾选 `L1 · unique-lines`，可上下移动。`L1` 到 `L8` 对应登记顺序。每次点击或用键盘确认时才启动程序。取消勾选即可停用，删除登记并应用会移除按钮，脚本由你管理。
3. 编写自己的程序时，从标准输入读到 EOF。选文按 UTF-8 原样传入，保留空白及换行。程序须在 3 秒内以状态码 0 退出，将结果写到标准输出。输入和输出各限 64 KiB，须为非空 UTF-8 文本且不含 NUL。超时、错误或结果过期时保留原剪贴板。脚本应把选文当作数据处理。

CLI 用 `./luna config get selection` 查看当前值。`selection.local` 登记文件名，`selection.items` 启用按钮并决定顺序。两个数组均为整组替换，下面的最小示例只保留复制和去重。MCP 的 `apply_config` 接收相同的 `changes`，配置需要 `rules` 权限。

```sh
./luna config apply '{"selection":{"local":["unique-lines"],"items":["copy","local:unique-lines"]}}'
./luna selection show
./luna selection list
./luna selection invoke '{"id":"local:unique-lines","revision":"REPLACE_WITH_LIST_REVISION","confirm":true}'
```

在已解锁的 XP 会话中操作当前选区。可从另一个终端连接调用，保持原窗口焦点。工具栏已显示时可直接列出操作。把示例里的版本值换成 `list` 刚返回的 `revision`。`selection.dismiss` 也用该值收起工具栏。MCP 用 `run_action` 调用对应操作，如 `{"action":"selection.invoke","arguments":{"id":"local:unique-lines","revision":"REPLACE_WITH_LIST_REVISION","confirm":true}}`。显示、列出和收起需要 `desktop`、`rules`，执行另需 `files`，链接、邮件和网页操作还需 `transfer`。本地动作成功返回 `{"copied":true}`。选区已变化时重新列出，超时后先核对剪贴板。

### 显示语言

在「开始 → Omarchy XP 主题设置 → 桌面 → 显示语言」点「更改语言…」，打开 Omarchy 的语言选择器。也可以按 Ctrl+F 搜索「语言」或 `language`。此处更改整个 Omarchy 会话的显示语言。Luna 支持中文（简体、繁体）、英语、印地语、西班牙语、阿拉伯语、法语、孟加拉语、葡萄牙语、印度尼西亚语和乌尔都语。西语地区共用墨西哥译文，葡语按巴西和其他地区分别匹配。可选地区取决于 Omarchy 版本，缺少译文时显示英文。

桌面、开始菜单、任务栏、设置、资源管理器和锁屏随选择刷新。「我的电脑」及配套工具关闭窗口后重新打开即可切换。安装、更新和卸载命令在启动时读取当前语言，Omarchy 插件列表的静态说明在安装或更新时生成。文件和文件夹使用真实名称，第三方应用与命令输出使用各自提供的文本。

### 主题版本更新

在「更新和线材」的「Omarchy XP 主题更新」中点「立即检测」。出现新版后点「安装更新」，安装器会再次核对发布版本。这里的检测间隔与下方的软件包更新各自生效。

定时检测和自动安装默认关闭。选择 15 分钟到 7 天的检测间隔后，XP 会在解锁时按间隔检查 GitHub Releases，检测到新版时提示。勾选自动安装后，安装器沿用已安装的桌面或完整范围。需要输入管理员密码时，在这里手动安装。更新会重启 Omarchy Shell。稳定版只自动升级到更新的稳定版。需要撤回更新时运行 `omarchy-xp rollback`。

### 日历与订阅

点任务栏时钟查看日历。默认离线显示 1900 至 2100 年的农历日期，包含闰月。在「日历」中可以关闭农历，按名称或地区代码搜索并订阅多个国家或地区的 Google 节假日日历。列表有 250 个条目，部分地区的上游日历为空，界面会提示。

也可添加一个 Apple 日历、Google 日历或其他提供方的公开 `https://` 或 `webcal://` iCalendar 地址。支持全天、跨日及常见的按年重复事件。一个年度规则可以列出多个月份、日期或星期，例如每年 5 月和 9 月的第一个星期一。日历会计入补充日期，跳过排除和取消的日期。

打开日历时读取本机缓存，过期后每天刷新一次。失败时显示上次的结果，15 分钟后可重试。带标记的日期可悬停或点按查看节日。订阅地址保存在私有文件 `~/.config/omarchy/luna-calendar.url`，取消自定义订阅会删除地址及对应缓存。

### Omarchy 设置和插件

在「Omarchy 设置」中调整工作区布局、圆角、间距、透明度、系统动画、夜灯、文字大小、图标、任务栏、时钟、程序坞、通知、休眠、电源和默认应用。可用项随本机 Omarchy 命令和硬件变化。字体、键盘、地区、网络等设置可通过页面内的入口打开原生菜单。此处对 Omarchy 的更改作用于整个会话。

在「Omarchy 插件」中按名称搜索，查看来源和启用状态。可通过 HTTPS Git 地址安装插件，确认后启用、停用、更新或移除。内置组件及 Luna 自身受保护。更新和移除前会核对插件路径、来源及本地改动。插件重新加载时设置窗口可能关闭。

## 桌面小组件

右键桌面选择「桌面小组件 → 添加小组件」，或打开「Omarchy XP 主题设置 → 桌面小组件」。点组件名称即可添加到当前屏幕。首次使用时桌面为空。每个实例分别保存显示器、位置、尺寸、外观、不透明度和内容。

| 组件 | 操作 |
| --- | --- |
| 模拟时钟、数字时钟 | 选择本地时间或固定 UTC 偏移。数字时钟可设置 12 小时制和标签。 |
| 日历 | 用箭头切换月份，点日期看农历和常见节日，点月份回到今天。可通过选项 `holidays` 补充以 YYYY-MM-DD 为键的节日名称。 |
| 天气 | 点击卡片设置城市。允许联网时使用 [Open-Meteo](https://open-meteo.com/) 查询城市和天气，缓存 30 分钟。可切换摄氏度与华氏度。 |
| 系统监控 | 与任务栏共享采样，点击读数打开资源查看器。 |
| 便利贴 | 点击正文输入，停笔后自动保存。移除实例会一并移除该便笺。 |
| 音乐播放器 | 控制正在播放的 MPRIS 播放器，按钮随播放器能力启用。 |
| 倒计时 | 设置分钟数与标签，点击开始、暂停或重置。结束时发送通知，锁屏期间到期的提醒留到解锁。 |

右键组件可改尺寸、外观、锁定、复制或移除。开启「编辑小组件布局」后拖动组件或右下角，按 Esc 结束。键盘可用 Tab 选中组件、方向键移动、Shift 加方向键缩放、Enter 打开设置。主题设置还可控制显示、网格吸附、避让图标、联网和电池节能。临时拔掉显示器时，组件回到主屏，重新连接后恢复。

在此页点「一键安装 Agent 技能」，将 [luna-make-widget](../alextjy.luna/widgets/luna-make-widget/SKILL.md) 安装到 `~/.agents/skills/luna-make-widget/`。让支持该目录的 Agent 重新发现技能后，可以说「在主屏幕右上角做一个显示 CPU 和内存的玻璃风格小组件，先预览再放置」。设置页可以更新或卸载技能。手动修改的同名技能会保留。

### 开发自定义小组件

在「自定义小组件」中输入新文件夹的绝对路径，末级名称用 `desk-card` 这类小写名称。选择「自定义 QML → 创建示例」，即可得到一张问候和日期卡片。已有目录会保留。也可以从八种内置模板开始，例如选「系统监控」后修改 `manifest.json` 中的 `items`。

1. 在编辑器中打开源目录。`manifest.json` 定义 ID、尺寸和默认选项。把 `Widget.qml` 中的 `pixels: 22` 改为 `pixels: 18`，在 `i18n/zh-CN.json` 中把 `greeting` 改为「早上好」。同步维护 `zh-TW.json` 和 `en.json` 的同名键。请保留根对象的 `required property var api` 和 `Luna/` 控件目录。
2. 点「校验并预览」。宿主在离线沙箱中生成图片，使用样例数据。出错时按提示修改文件再试。校验、预览和安装需要 `bubblewrap` 和 `qt6-declarative`。
3. 点「安装 → 添加小组件」。在已放置的实例中修改「标签」，问候语会显示这个名字。修改源码后重新安装同一 ID，所有实例更新并保留各自的标签与位置。「重新加载」只重读已安装版本。

已安装环境使用 `omarchy-xp widget`，源码入口为 `./luna widget`。以下命令在当前工作目录新建示例，使用 `local.desk-card` 作为包 ID，使用 `welcome` 标识桌面上的这一个实例。

```bash
omarchy-xp widget create desk-card --template custom
omarchy-xp widget validate desk-card
omarchy-xp widget preview desk-card --language zh-CN --style glass --output desk-card.png
omarchy-xp widget install desk-card
omarchy-xp widget place local.desk-card --key welcome --screen primary --anchor top-right
omarchy-xp widget set welcome '{"options":{"label":"工作室"}}'
omarchy-xp widget list
```

已安装的组件包可以用 `omarchy-xp widget rollback local.desk-card` 恢复上一版。当前包损坏时，重装会保留上一版和损坏副本中的本地修改。`omarchy-xp widget uninstall local.desk-card` 移除包和全部实例，保留源码目录。

自定义 QML 默认由沙箱定期生成静态视图。需要实时交互时，审阅源码、导入和辅助脚本，在预览后勾选以桌面权限运行，或使用 `install 目录 --trust`。受信任的 QML 享有与桌面相同的用户权限，可处理点击。Python 数据脚本在独立离线沙箱里执行。在线数据源由宿主按联网偏好读取。

XP MCP 用 `omarchy-xp mcp --allow files --allow desktop` 启动。用 `list_capabilities` 查询 `widget.create` 等操作。`run_action` 和 `omarchy-xp run` 共用参数，目录使用绝对路径。创建、校验和预览需要 `files`，管理组件包、实例和布局另需 `desktop`。支持离线开发，有桌面会话时会检查锁屏。以下每行是一次 `run_action` 的参数。

```jsonl
{"action":"widget.create","arguments":{"directory":"/home/me/desk-card","template":"custom"}}
{"action":"widget.validate","arguments":{"target":"/home/me/desk-card"}}
{"action":"widget.preview","arguments":{"target":"/home/me/desk-card","language":"zh-CN"}}
{"action":"widget.install","arguments":{"directory":"/home/me/desk-card"}}
{"action":"widget.place","arguments":{"id":"local.desk-card","key":"welcome"}}
{"action":"widget.set","arguments":{"key":"welcome","changes":{"options":{"label":"工作室"}}}}
```

预览返回 `image`（PNG 数据 URL）和声明的 `feeds`。预览目录时还会返回 `digest`，安装时将它作为 `expected` 传入即可核对源码是否有改动。`allowFeeds: true` 需要 `network`，`trust: true` 需要 `network`、`lifecycle` 和 `confirm: true`。用 `widget.list` 检查实例。`widget.frame` 和 `widget.data` 另需 `network`，读取实例的实际数据。`widget.skill` 另需 `agent`。卸载组件包用 `widget.uninstall` 并传 `id` 和 `confirm: true`。

### 在一个小组件里组合联网和本机数据

可以让 Agent「做一个工作台，显示 GitHub 仓库的星标数、本机 CPU 使用率和构建队列，先用样例预览，再放在右上角」。小组件能订阅系统资源、显卡、网络流量、电池、正在播放的曲目和可用更新。其他应用可以将要分享的字段导出为 `~/.local/share/omarchy-xp/widget-data/queue.json`。宿主只按声明读取该目录中的普通 JSON 文件。

安装时核对接口地址，勾选「允许宿主读取此包声明的 HTTPS 数据源」，或使用 `omarchy-xp widget install 目录 --allow-feeds`。每个包最多声明四个公开 HTTPS 接口、四个本机 JSON 文件，每份数据上限 64 KiB。宿主使用固定地址直接请求 JSON，组件可以在沙箱内组合数据。预览使用样例，支持 `preview 目录 --samples 样例.json`。声明格式和 Python 示例见 [Agent 技能](../alextjy.luna/widgets/luna-make-widget/SKILL.md#combine-local-and-online-data)。

在「已放置的小组件」中选择实例，可以查看来源并单独开关本机读取和联网更新。关闭该实例的联网开关会同时隐藏缓存。底座的联网开关控制全局刷新，关闭后可以继续查看上次的缓存。关闭全局本机数据会暂停小组件的本机订阅和文件读取。这些开关管理宿主提供的数据，受信任的进程内 QML 拥有桌面权限。

布局与便笺保存在 `~/.config/omarchy/luna-widgets.json`，组件包保存在 `~/.local/share/omarchy-xp/widgets/`。切出 XP 时桌面宿主随主题停用，切回后读取布局。卸载主题会移除由主题安装且未改动的技能，保留个人布局和组件包。

## 任务栏资源监控

![选择并排序任务栏指标，预览双行布局](../alextjy.luna/resource-monitor.png)

深蓝色任务栏的最右端默认分两行显示上传、下载速度和 CPU、内存使用率，每秒刷新。停留半秒显示分区预览，使用率与容量并排显示，网速和累计流量分列显示。单击默认打开或切回内置「资源查看器」。右键也能打开查看器、勾选显示项目、打开设置或隐藏监控。

![按系统活动、网络和磁盘分区的悬停预览，使用示例数据](media/resource-preview-zh-CN.png)

从「开始 → Omarchy XP 主题设置 → 资源监控」进入，也可以在主题设置里搜索 `btop`。勾选「在任务栏显示资源占用」可恢复隐藏的监控。

- 勾选和移动显示项目，在蓝色预览栏查看单行或双行布局。「背景图表」可选百分比占用条或最近 60 次采样的滚动曲线。
- 刷新间隔可选 0.5、1、2 或 5 秒。默认跟随系统路由选择网卡，也可指定网卡。网速支持 B/s 和 b/s，内存可显示使用率、已用容量或可用容量。
- 「单击打开」可选择资源查看器、btop++、其他已安装的应用，或关闭单击操作。升级时沿用已保存的应用选择。

交换空间、CPU 温度、GPU 使用率和温度等项目依赖系统及驱动提供的数据，读数缺失时显示 `--`。任务栏勾选显卡指标、显示悬停预览或查看器实时刷新时，才会读取 GPU 数据。AMD 卡优先读取驱动提供的繁忙比例。Intel Xe 和 i915 按当前用户可读的 DRM 客户端计数估算最忙的引擎，新客户端最长约 10 秒后纳入。NVIDIA 卡可通过本机的 `nvidia-smi` 提供读数。

### 资源管理器

![资源查看器总览中的历史曲线与进程排行](../alextjy.luna/resource-viewer.png)

任务栏与资源管理器共用一个采样进程、刷新间隔、网卡和网速单位。在「网络」页切换网卡，任务栏同步切换。暂停后，查看器和 `resources.history` 一起冻结，可见的任务栏继续刷新。暂停、最小化、切到其他工作区或关闭窗口时，采样器停止读取进程列表。

锁屏或所有需要读数的界面都隐藏时，后台采样停止。恢复后继续记录，历史曲线可能有间断。需要即时读数时，CLI 和 MCP 可独立调用 `resources.snapshot` 或 `resources.processes`。

- 窗口较窄时，从顶部下拉列表选择页面。Ctrl+Tab 和 Ctrl+Shift+Tab 前后切换，F5 或 Pause 暂停和恢复采样。
- 点击总览中的 CPU、内存、GPU、磁盘、网络或电源与温度，查看各核心负载、交换空间、磁盘余量、各网卡收发量和电池等详情。可切换最近 1、5、15 分钟的曲线，查看平均值、峰值，或悬停查看采样值。历史只保存在内存中。
- CPU、内存、交换空间、GPU 和磁盘占用达到 70% 时标橙色，达到 90% 时标红色。温度阈值为 80°C 和 90°C。进程表按单核负载的 50% 和 90%、物理内存的 5% 和 15%、读写速率的 10 和 100 MiB/s 分别标色。

![CPU 历史曲线、各核心负载与进程排行](media/resource-cpu-zh-CN.png)

#### 跟踪进程

- 点击排行中的进程进入详情，或按 Ctrl+F 搜索进程名、PID 或用户。点击列标题排序，勾选「按名称分组」合并同一用户的同名进程。CPU 百分比以整台机器为基准，内存按驻留集统计。
- 可筛选当前用户、其他用户或活动进程。选中进程后开始记录它的 CPU 和内存曲线。排名变化时继续跟踪同一进程。点击父进程、子进程或分组成员可跳转。
- 对有权限的进程可查看并复制命令行，确认后请求退出或强制退出。按 Esc 依次收起详情、清空搜索、返回总览和关闭窗口。

![可搜索的进程列表，显示 CPU、内存和磁盘读写](media/resource-process-zh-CN.png)

## 网上邻居

双击桌面「网上邻居」打开 Tailscale 控制面板。面板使用本机的 `tailscale` 和 `tailscaled`，可登录、添加或切换账户、连接和断开网络，也可打开管理控制台。选择「退出登录」并确认后，本机的设备密钥会失效。临时离线可选「断开连接」。

窗口顶部显示连接状态和当前账户。点击本机名称旁的「复制 IP」可复制首个地址，点击下拉箭头可选择 IPv4、IPv6 或 MagicDNS 名称。左侧「网络详细信息」显示所属网络、MagicDNS 和密钥到期时间。窗口较窄时，点击左上角的「网络任务」或按 F9 可在任务和设备列表间切换。

连接后，设备列表包含本机和其他设备，优先显示 Tailscale 管理控制台中的名称。本机名称后标有「本机」。可按在线状态或出口节点筛选，按 Ctrl+F 搜索设备名、系统主机名、IP 地址或用户。按回车进入列表，选中设备后按 Ctrl+C 复制 IP，双击设备可分别复制各个地址。选中其他设备时，可用列表下方的按钮或右键菜单测试连接，双击查看连接方式、最近握手和收发流量。

面板每 5 秒读取一次本机 Tailscale 的设备状态，切回窗口时也会刷新。点击「刷新」或按 F5 可立即重读。底部显示上次成功读取的时间，有网络健康提示时点击「详细信息」可查看全文。网页上的更改同步到本机后会出现在面板中。

右键「网上邻居」选择「属性」，或在面板中点击「更改设置」。四个页面包含 Linux 客户端的 21 项偏好，当前版本支持的项目可编辑。

- 「常规」管理账户昵称、计算机名、DNS、子网路由接收、更新检查和自动安装。
- 「路由」选择出口节点，设置局域网访问，发布出口节点和子网路由，或将本机用作应用连接器。点击面板上方「出口节点」旁的「选择」可直达此页。
- 「访问」管理入站连接、Tailscale SSH、网页管理、设备安全状态共享和本机操作员。
- 「高级」设置 Netfilter 模式、子网路由源地址转换、有状态过滤、中继 UDP 端口和静态端点。

点击「确定」只提交改过的项目。需要管理员权限时，系统会请求授权。这些偏好由 Tailscale 保存，卸载主题时保留。「Tailscale 工具」列出本机客户端提供的子命令，可查看帮助、输入参数并在内嵌终端中运行。

## 宽带连接

![宽带连接中的代理组、节点延迟与测速操作，使用示例数据](../alextjy.luna/files/broadband.png)

双击桌面上的「宽带连接」，或右键选择「属性」，打开 Mihomo 控制面板。面板连接本机正在运行的 Mihomo，默认使用 `127.0.0.1:9090`。如果连接失败，在「控制器」里按 Mihomo 的 `external-controller` 选择回环地址和端口。配置了 `secret` 时，填写 API 密钥再点「连接」。密钥仅在当前窗口使用。

- 连接后首先显示「代理组」。可搜索节点、指定测速地址和超时，点击「测延迟」查看全组结果。双击节点或点「切换节点」会立即影响新连接。测速组和故障转移组还可恢复自动选择。
- 「常规」可切换规则、全局、直连模式，设置日志级别、进程查找、出站网卡、IPv6、并发连接和域名嗅探。
- 「端口」可设置混合、HTTP、SOCKS、Redir 和 TProxy 端口，设为 0 可关闭对应监听。还可设置绑定地址、允许或阻止访问的 IP 网段和免验证网段。
- 「TUN」可开关虚拟网卡，设置协议栈、设备名、MTU、DNS 模式、DNS 劫持和路由。
- 「高级」可按网段、网卡、UID 等设置 TUN 路由和过滤条件，调整传输参数，配置 Shadowsocks、VMess 和 TUIC 监听。
- 「运行状态」显示流量、活动连接、规则及命中次数、代理订阅和规则订阅。可以断开连接、启停规则、更新订阅和检查代理健康状态。
- 在「控制器」中选择「载入 YAML」，可打开或粘贴完整配置，设置 DNS、代理、规则等配置文件选项。点「替换运行配置」会覆盖当前运行设置和待提交的修改。

点「应用」或「确定」提交改过的设置，面板会重新读取内核的实际值。更改仅对运行中的内核生效，原始 YAML 文件保留。按 F5 刷新，或在「控制器」里点「重新加载配置文件」并确认，用磁盘上的配置替换运行设置。[Mihomo 控制器 API](https://wiki.metacubex.one/api/)

## 软件包管理器

![已安装的软件包、来源、当前版本与可用更新，使用示例数据](../alextjy.luna/files/updates.png)

点击开始菜单左下角的「软件包管理器」或待更新提示，也可以从「开始 → 更新 → Omarchy」打开。左栏显示各来源在当前筛选条件下的包数。支持 Omarchy、Pacman、AUR / 本地、mise 和用户安装的 Omarchy 插件，并自动识别可用的全局 npm、uv 工具和 Flatpak。Pacman 在同步仓库中找不到的包统一列入「AUR / 本地」。

- 在「**已安装**」里按 Ctrl+F 搜索包名和描述，可用空格分开多个关键词。找不到时按回车，直接用同一关键词查找可安装的包。点「大小」按占用空间排序，底栏统计有大小数据的包。
- 左栏可筛选手动安装、依赖安装和孤立依赖。窗口较窄时，点「筛选」选择来源和安装类型。高度有限时，点选中包名旁的箭头展开详情，再点一次返回列表。「孤立依赖」采用 `pacman -Qdtq` 的结果，排除仍被其他包用作可选依赖的包。
- 下方的**依赖关系查看器**并排列出「依赖项」和「依赖此包」。点击加号展开下一层，双击进入关联包，点「后退」或按 Alt+← 返回。Arch 包可跨来源追踪，Flatpak 显示运行时关联，npm 显示直接依赖。
- 在「**查找软件包**」里输入关键词后按回车，选中搜索结果并点「安装」。选择 Plugins 时输入插件的 HTTPS Git 地址，选择 uv 时输入 PyPI 工具全名。mise 安装到全局配置，卸载时按选中的版本处理。
- 在「**可更新**」里选中一个包，下方「更新详情」显示完整版本变化和来源。部分来源还提供仓库、下载大小、更新后大小、软件说明和项目网址。Flatpak 同版本更新会显示提交号变化。按 Ctrl+F 可按包名、版本、来源、仓库或说明筛选。多选时可逐包比较版本。
- 选择包更新，或使用顶部的「按来源更新」菜单和「全部更新」按钮。正式版 Omarchy 和其他 Pacman 仓库包会一并升级。开发版仅有 Git 源码更新时可以单独更新该仓库。Plugins 检测 Git 管理的插件。

按住 Ctrl 或 Shift 多选，按 Ctrl+C 复制包名。批量安装、卸载或更新前可核对包名、来源和版本。卸载预览列出仍需这些包的软件和可选依赖关系。跨来源批量操作中，某一步失败时会停止后续步骤，已完成的更改会保留。

在「交互终端」直接输入密码或确认选项，按 Enter 提交。支持中文输入法、Tab、方向键和退格。右键选择「粘贴」或按 Ctrl+Shift+V、Shift+Insert 粘贴，自动去除换行和控制字符。按 Ctrl+C 向当前进程发送中断。

运行中或结束后，点击「完整输出」可以从头查看并复制本次命令的标准输出和错误输出，包括清屏前的内容和进度变化。关闭密码回显时输入的内容不会进入记录。记录保留到下一次操作或关闭窗口。更新期间可以最小化，结束后自动重新读取安装清单并检测更新。按 F5 手动刷新。某个来源失败时，点击「错误详情」查看原因。

在「开始 → Omarchy XP 主题设置 → 更新和线材 → 软件更新」里设置检测间隔。默认每小时检测一次，可选 15 分钟到 24 小时或「仅手动检测」。开始菜单底部显示待更新总数和来源，来源较多时会自动换行。编译内嵌终端需要 libtsm 4.1 以上，版本检测使用 pacman-contrib 的 `checkupdates`、`yay`、`mise`、`git` 和相应渠道的命令。

### AppImage

在「已安装」或「查找软件包」选择 **AppImage** 来源，点击「安装 AppImage…」并选择本地文件。通常只需核对名称和图标，点击「安装」。管理器保留原件，将可执行副本保存到 `$XDG_DATA_HOME/omarchy-xp/appimages`（默认在 `~/.local/share` 下），并添加到开始菜单。

- **常规** 显示包内可用的名称、版本、图标和更新来源。可改名、换图标、创建桌面快捷方式或选择登录时自动启动。更新方式可跟随全局设置、检测后手动安装，或仅从文件更新。缺少受支持的更新源时，请选用「从文件更新…」。
- **启动** 默认跟随应用的终端设置。可更改终端模式、工作目录、启动参数和环境变量。带空格的参数用引号括起来，例如 `--title "My Editor"`。环境变量每行一项，例如 `QT_QPA_PLATFORM=wayland`。启动器以明文保存这些值。
- **预设** 勾选「安装成功后保存为通用预设」，下次安装自动填入桌面快捷方式、终端模式和更新方式。勾选「同时保存启动参数和环境变量」可以一起复用这两项。名称、图标、工作目录和登录启动由每个应用单独保存。

在「已安装」或「可更新」中选中一个 AppImage，点击详情栏或右键菜单里的 **修改配置…**。窗口显示当前设置，可直接改名、换图标或修改启动和更新选项。打开「预设」并点击「应用通用预设」，再到「常规」和「启动」核对结果。只有预设里包含的项目会被替换。点击「保存」使更改生效，点击「取消」放弃本次修改。

编辑时勾选「保存为通用预设」，也能用当前应用的设置更新通用预设。要清除通用预设，点击「恢复默认设置」，勾选保存为通用预设并完成保存。其他已安装的应用可按需重新应用预设。

安装后的更新沿用该应用的配置。悬停在版本上可查看区分不同构建的短摘要。

- 选中应用后，点击「从文件更新…」可以用另一份 AppImage 替换已安装的版本。点击「卸载」移除受管副本、快捷方式和登录启动项。切换或卸载主题后，另行安装的应用仍可使用。
- 按 F5 或等待定时检测。应用内嵌 HTTPS `zsync` 或 `gh-releases-zsync` 时，管理器通过 curl 读取发布者的更新信息。检测到更新后，可单独更新、按来源更新或全部更新。缺少可用更新源时，使用「从文件更新…」。
- 自动安装默认关闭。在「软件更新」里开启「接通电源时自动安装 AppImage 更新」后，定时检测会在桌面解锁且接通电源时安装受支持的更新。选择「仅手动检测」即可暂停。手动刷新只查版本。
- 更新会下载完整文件，校验大小、zsync 摘要、架构和更新来源。GitHub 提供 SHA-256 时也会核对。下载或校验失败时保留当前版本，可在「错误详情」或「完整输出」中查看原因。

## ClamAV 控制面板

「ClamAV」位于开始菜单底部「软件包管理器」左侧。打开菜单时读取防护状态，菜单保持打开时每 15 秒刷新。扫描引擎和实时扫描都在运行且能读取检测日志时，按钮显示「防护中」。若显示「未安装」，点击并确认后可通过 Pacman 安装。

发现威胁时按钮变红，显示近 24 小时和未标明时间的待处理记录数，悬停可查看防护状态。计数汇总最近 50 条去重后的服务日志检测记录和面板的手动扫描结果。面板每 15 秒刷新，也可按 F5。

- 在「**防护**」中启动、停止或重启扫描引擎、实时扫描、FreshClam 和每日更新定时器，设置开机启动，立即检查更新或重新加载病毒库。「防护设置」可管理监控文件夹、访问拦截和扫描限制。「更新设置」可调整每天检查次数、超时和下载验证。按提示授权，设置由 `sudoedit` 写回，重启相关服务后生效。「服务日志」显示最近的运行记录。
- 「**快速扫描**」检查下载、桌面和文档文件夹。在「**扫描**」中也可以选择主目录、全系统、自选文件夹或单个文件。扫描使用当前账户权限，可设置文件类型、启发式检测和扫描限制，随时停止并保存报告。
- 在「**威胁处理**」中选择一条记录，可移入隔离区、永久删除或忽略本次提醒。隔离和删除原文件前，面板会复扫并核对威胁名称。处理仅适用于本人拥有的普通文件。隔离采用同一文件系统内的移动，恢复时保留原位置已有的同名文件。已忽略的记录可在「已处理记录」中重新提醒。
- 在「**VirusTotal**」中输入个人 API 密钥，密钥仅在本次面板会话中使用。「新增文件」列出下载目录或自选文件夹中最新的 15 个文件。也可浏览或输入指定路径，或从「扫描」的单个文件和「威胁处理」的记录进入。已隔离的样本可直接检测，无需恢复。
- 「**查询 SHA-256**」确认后只发送文件哈希。「**上传并检测**」会显示待上传文件和哈希，确认后将完整样本提交到 VirusTotal 标准服务。报告可能公开，样本可能与安全合作伙伴及客户共享。面板每 20 秒查询一次进度，取消本地查询后可点「查询检测进度」继续。取消无法撤回已提交的样本。
- 点「**请 Agent 分析**」可预览并发送扫描摘要、单条威胁记录或 VirusTotal 检测结果。面板通过 `omarchy-agent-prompt` 调用 Omarchy 默认 Agent，分析结果在 Agent 窗口中查看。发送内容限于预览中的文字。

面板的隔离区和检测记录存放在 `$XDG_DATA_HOME/alextjy.luna/clamav`（默认 `~/.local/share/alextjy.luna/clamav`）。由系统服务自行移走的文件仍由该服务管理。卸载主题时会保留用户的隔离文件和自行修改的 ClamAV 设置。

## 罗技设备

打开「开始 → Omarchy XP 主题设置 → 桌面和系统 → 罗技设备」，或按 Ctrl+F 搜索 OpenLogi。此页嵌入本机的 OpenLogi 桌面客户端。OpenLogi 偏好设为跟随系统时，界面使用 Omarchy 的显示语言。

首次使用可从页面打开「软件包管理器」，在 AUR 安装 `openlogi-bin`，在官方仓库安装 `xorg-server-xvfb`。回到罗技设备页，按提示点「启动服务」。OpenLogi 只允许一个客户端运行。如果它已单独打开，关闭该窗口后按 F5 重新载入。[OpenLogi 安装说明](https://github.com/AprilNEA/OpenLogi#linux)

设备页支持网格、列表和轮播视图。OpenLogi 默认会按型号获取外观图和按键位置，在「设置 → 资源」中可管理自动下载、刷新和清除缓存。离线时优先使用已有资源。选择设备后，可直接点图上的按键、编辑应用配置文件和操作环，或调整指针、滚轮、Easy-Switch、键盘、灯光、音频及摄像头等选项。可用页面由设备和 OpenLogi 的 Linux 支持情况决定。

要录制 Ctrl+F、Ctrl+Tab 或 F5 等主题设置快捷键，先勾选底部的「将所有快捷键发送到 OpenLogi」，再点「录制」。取消勾选即可恢复设置窗口的快捷键。

在设备首页点「添加设备」进行接收器配对，点「Flow」管理跨电脑切换，点「设置」管理 OpenLogi 偏好。点底部「返回」可关闭子窗口。小屏可以切换「实际大小」和「适应窗口」。完整页面按 OpenLogi 自己的操作保存设置。切页或锁屏时关闭内嵌客户端，后台服务继续执行已保存的设置。

右上角的「快捷设置」通过 `openlogi api` 读取电量、DPI、回报率、SmartShift 和 Fn 锁。点「应用」写入并回读，点「撤销更改」放弃草稿。此模式只需 OpenLogi 命令行和用户服务。「设置按键…」打开主题的「触控操作」，这里的中键和侧键规则适用于所有鼠标。OpenLogi 保存的设备配置在卸载主题后仍可沿用。

![罗技设备快捷设置中的电量、指针速度和滚轮选项，使用模拟设备数据](../alextjy.luna/openlogi.png)

## 线材查看

打开「开始 → Omarchy XP 主题设置 → 更新和线材 → 线材查看」。默认开启插线提示，浮窗在主屏幕边缘显示约 4 秒，鼠标停在上面可继续查看。勾选「连接期间常驻屏幕」后，浮窗每秒刷新，拔线后移除对应连接。点「查看当前连接」可随时查看，也可开启边缘标记。单击标记立即展开，悬停 300 毫秒也会展开。悬停展开后，鼠标离开标记和浮窗 300 毫秒便会自动收起，期间移回可继续查看。关闭插线提示会停止监听。

浮窗分别列出线材额定规格、USB PD 协商的电压、电流和功率、充电器上限及端口输出。线材芯片可提供速率、厂商 ID、有源或无源类型、扩展功率范围（EPR），以及无源线材的估算长度。具体读数取决于 Linux 内核和硬件公开的信息，协商功率表示供电约定，实际耗电量会随负载变化。未上报的额定参数显示为未知。USB 2/3/4、雷电、HDMI、DisplayPort、以太网和音频接口按系统提供的连接状态显示。

接入扩展坞时可查看各设备的连接速率、Thunderbolt 或 USB4 带宽和显示器刷新率。存储设备和 SD 卡的 100 GB 传输时间按链路或总线速率估算。点击「弹出」会通过系统的 `gio` 请求安全移除已挂载的外接盘。功能参考 [CablePeek](https://github.com/diegobruegger-prog/cablepeek)。

## 窗口管理

打开「开始 → Omarchy XP 主题设置 → 窗口管理」。「拖动与吸附」按屏幕方位排列四边和四角的动作。将指针移到对应位置，或按 Tab 选中一项，在中央查看吸附预览。拖动滑块可预览边框粗细和不透明度。空间较小时，各项依次排列。「恢复窗口设置默认值」会重置窗口、任务栏手势和快捷键的设置。

- 在「触发角」给四个角分别选择开始菜单、窗口总览、显示或恢复桌面、切换工作区等动作。默认全部关闭，停留时间可从 150 到 1500 毫秒中选择。移开指针可取消，离开角落后再次进入才会重新触发。
- 将鼠标停在 Luna 标题栏的最大化或还原按钮上半秒，或右键单击、触屏长按此按钮，即可打开分屏九宫格。点选位置或按数字键确认，Esc 取消。左键单击仍可最大化或还原。
- 在窗口菜单里选择「窗口分屏」或按 P，再按数字键选择位置。按小键盘的排列，7、8、9 对应左上角、上半屏、右上角，4、5、6 对应左半屏、居中、右半屏，1、2、3 对应左下角、下半屏、右下角。Esc 返回上一级。连续换格后选「还原」，可回到分屏前的平铺状态或浮动位置。
- 选择「移动」或「大小」后，用鼠标或方向键调整，单击或按回车确认。方向键每次移动 8 像素，按住 Shift 可逐像素微调。触屏可在菜单关闭后单指拖动、松手确认。按 Esc 或在触屏拖动期间放下第二根手指，可撤销本次菜单调整，包括联动的相邻窗口。
- 拖动分屏窗口之间的边框可同时调整两侧。一个大窗口与两个小窗口共用分界线时，三个窗口一起调整。拖动四个窗口的交点可同时调整行高和列宽，调整范围受各应用的尺寸限制。
- 触屏上单指拖动 Luna 标题栏可移动窗口，双击可在最大化和还原之间切换。轻微抖动仍按点按处理。按住标题栏按钮时再放下第二根手指，会取消这次按钮操作。在应用内容区开始的多指操作交给应用处理。

拖动标题栏，让**鼠标指针**碰到屏幕边缘。预览框内的半透明暗色区域标出松手后的窗口范围，包括标题栏，并让开任务栏。移出触发区或按 Esc 可取消这次吸附。默认顶部最大化，左右边缘各占半屏，四角优先，各占对应的四分之一屏，底部中间留空。每台显示器独立计算，边缘默认宽 8 像素，角落沿边延伸 48 像素。预览边框默认蓝色、宽 4 像素、不透明度 72%，可调宽度和不透明度，也可换成绿色、金色或白色。

在「标题栏手势」和「任务栏手势」中，每项手势旁的蓝点代表手指，箭头表示移动方向。将指针移到该项、按 Tab 聚焦下拉框或轻点示意图，可重看动画。

将指针停在下表中的位置，双指滑动或捏合。达到触发距离时，指针旁的 XP 按钮会预览松手后执行的动作。改变方向可切换动作，滑回起点、按 Esc 或停顿 800 毫秒可取消。应用自行绘制标题栏时，按住 Super 可在窗口内使用手势。

| 指针位置 | 左右滑 | 上滑 / 下滑 | 捏合 / 张开 |
| --- | --- | --- | --- |
| Luna 标题栏 | 左右半屏，斜滑到对应角落 | 最大化 / 最小化 | 关闭当前窗口 / 切换全屏 |
| 任务按钮 | 切换同应用窗口 | 激活或恢复 / 最小化 | 关闭该应用的所有窗口 / 再次启动应用 |
| 任务栏空白处 | 切换当前工作区窗口 | 恢复 / 最小化当前工作区窗口 | 捏合还原当前工作区的分屏窗口 |

在「窗口管理 → 任务栏手势」里，任务按钮和空白处的滑动、捏合、张开都能单独设置。宽屏并排显示同一手势的两种动作，小屏按操作区域分组。任务按钮可直接分屏、居中或还原窗口，切换同应用窗口时也能找回其他工作区及已最小化的窗口。空白处可一次还原当前工作区的所有分屏窗口。完成双指手势后，指针停在原处。「分屏与快捷键」可调分屏间距、拖离时还原大小、分界线联动、窗口激活、指针跟随、手势修饰键和快捷键。

- 按住 Alt 滑向相邻显示器可移过去并居中。按住 Ctrl 左右滑可移到相邻工作区，上下滑可放到上半屏或下半屏。
- 按住 Shift 使用 3×2 网格，按住 Shift+Ctrl 使用 3×3 网格。中键单击标题栏默认还原并居中，在三列网格中选中间一列或中心格。
- 鼠标滚轮和键盘操作默认关闭。启用快捷键后按住 Ctrl+Alt，用方向键、WASD 或 IJKL 选择位置。两个方向键一起按可选角落，退格键居中。

## 无头配置与内置操作

源码目录用 `./luna`，安装后用 `omarchy-xp`。CLI 输出 JSON。所有操作都可以用 `run 操作名 'JSON对象'`，也可以把最后一个参数写成 `-` 从标准输入读取。先查询本机支持的操作和参数。

```bash
omarchy-xp status
omarchy-xp capabilities
omarchy-xp capabilities files.search
omarchy-xp config list
omarchy-xp config get windows.gap
omarchy-xp config set windows.gap 8 --dry-run
omarchy-xp config set windows.gap 8 --expected 0
omarchy-xp config get windows.gap
```

核对 `expected` 时保留原有 JSON 类型，布尔值与数字有区别。能力清单中的 `conditionalScopes` 列出按参数追加的权限。例如 `mole.run` 需要 `files`，子命令 `uninstall` 还需要 `packages`。

示例假设当前窗口间距为 0。`expected` 不匹配时返回 `conflict`。批量调整前可保存快照，用 `snapshot diff` 核对恢复范围。

```bash
omarchy-xp snapshot create before-layout
omarchy-xp config apply '{"windows":{"gap":8},"resources.interval":2000}' --dry-run
omarchy-xp config apply '{"windows":{"gap":8},"resources.interval":2000}'
omarchy-xp snapshot diff before-layout
omarchy-xp snapshot restore before-layout
omarchy-xp snapshot delete before-layout
```

`config export` 可直接交给 `config apply -`。`config reset windows` 与窗口管理页的重置按钮一致，保留触控页的长按时长和转向角度。`config reset all` 重置全部已知主题偏好。手势、输入法规则、图标排序等数组按整体替换。头像、快捷方式、文件管理器选项和第三方服务各有自己的操作入口。主题快照只覆盖 `config list` 列出的偏好。

| 任务 | 入口与使用方式 |
| --- | --- |
| 主题与系统 | `wallpaper.list`、`avatar.list`、`sounds.list`、`system.list`。用 `system.get` 查候选项，`system.set` 支持预览和条件更新。 |
| 主题设置窗口 | 在已解锁的 XP 会话运行 `omarchy-xp desktop settings` 打开或激活窗口。MCP 以 `desktop` 权限调用 `run_action` 的 `desktop.settings`。可传 `{"page":"resourceTab"}` 跳页，省略时沿用当前页。用 `capabilities desktop.settings` 查看页面标识。 |
| 桌面 | 从 `desktop.icons` 取 key 交给 `desktop.open`。用 `desktop.refresh` 刷新桌面，用 `desktop.action` 调节音量、亮度或控制媒体。用 `apps.list` 搜索应用，`shortcuts.edit` 按原 ids 增删快捷方式，`shortcuts.undo` 用最新 ids 和 removed 撤销移除。用 `tray.drawer` 展开托盘，`tray.set` 调整图标。 |
| 窗口与工作区 | 从 `windows.list` 获取 id 和 pid，交给 `windows.action`。用 `focus` 切换窗口，用 `maximize` 或 `restore` 单独最大化或还原目标窗口。同一工作区内其他窗口保持原来的大小。列表中 `fullscreen` 为 1 表示最大化，2 表示全屏。网格可选 `2x2`、`3x2`、`3x3`，中间格 `middle` 需要三列。用 `workspaces.action` 批量最小化、还原或切换工作区，用 `workspaces.reorder` 调整顺序。 |
| 通知与剪贴板 | `notifications.list` 读取当前通知，传 `{"history":true}` 读取历史。按当前 id、revision 关闭或确认激活。用 `clipboard.copyText` 复制文本，`clipboard.copyPaths` 复制路径。粘贴前读取 `clipboard.list`，将 items 和 mode 作为 expected 和 mode 提交。 |
| 随手栏剪贴板来源 | 在已解锁的 XP 会话中启用随手栏的剪贴板和 Omarchy 历史。运行 `omarchy-xp clipboard sources` 或用 MCP 的 `run_action` 调用 `clipboard.sources`，需要 desktop 和 files。按 Omarchy 历史从新到旧返回 index（从 0 起）、type、source（inferred 或 unknown）、appId 和 app。结果只含来源信息和条目类型、顺序。 |
| 开始菜单 | `menu.list` 列出当前可见项。用返回的 submenu 作为下一次的 parent。`menu.activate` 需要 parent、id、revision 和 `confirm: true`，执行前会重新检查菜单项。 |
| 设备与资源 | `system.about`、`input.list`、`devices.list`、`cables.list`。罗技设备先读当前值，再提交 before 和 draft。`resources.snapshot` 用 `{"mode":"viewer"}` 读取详细采样。`resources.processes` 支持搜索、分组和排序。`resources.history` 可读最近 1、5、15 分钟已有采样。`resources.pause` 冻结或恢复已打开的查看器。 |
| 文件 | `files.settings`、`files.configure`、`files.search`、`files.usage`、`files.properties`、`files.help`。使用绝对路径。目录视图按 path 或 location（`computer`、`trash`、`search`）设置。关闭 rememberViews 后统一读写全局视图。`files.open` 可传 `app` 选择应用，也可为目录传临时 `layout`（`list`、`tiles`、`columns`、`split`），两者互斥。仅 `split` 接受 `panes`（2–64）和 `perRow`（1 到窗格数），默认各为 2。运行 `omarchy-xp files open '{"path":"/tmp","layout":"split","panes":5,"perRow":3}'` 按每行 3 个打开 5 个窗格。MCP 的 `files.open` 用相同参数，需 desktop、files 和已解锁的 XP 会话。本次布局独立于已保存的视图。`files.terminal` 在指定目录打开终端。 |
| 预览与压缩 | `files.preview` 和 `archive.preview` 可读取文本、图片、PDF 页和音视频分块。图片用 step 选上一张或下一张，压缩包用 member 选成员。`files.compressImage` 指定输出路径，`files.compressImages` 批量在原图旁生成副本，maxEdge 为 0 时保留原尺寸。 |
| 回收与撤销 | `trash.properties` 按文件系统显示数量和剩余空间。清空前调用无筛选的 `trash.list`，核对 items，将返回的 expected 原样连同 `confirm: true` 交给 `trash.empty`。只清理清单中身份相符的项目。把可逆操作返回的 undo 数组作为 `files.undo` 的 steps。永久删除和替换文件前用 `files.properties` 核对 identity。 |
| 服务 | `tailscale.status` 可传 filter 搜索设备或用户，state 可选 all、online、offline、exit。用 `tailscale.settings` 查设置。`mihomo.groups`、`mihomo.connections`、`mihomo.rules` 和 `mihomo.providers` 支持 filter。修改规则使用返回的原始 index。Mihomo 从进程环境读取 MIHOMO_HOST、MIHOMO_PORT、MIHOMO_SECRET。用 `syncthing.folders` 读取本机同步目录，`localsend.discover` 发现接收设备。 |
| 软件包终端 | XP 会话解锁且软件包命令运行时，使用 `packages` 权限调用 `packages.terminal` 读取最近输出和 `revision`。调用 `packages.input` 时带上该版本、`confirm: true` 和 `text`（最多 4096 个 UTF-8 字节）。例如 JSON 字符串 `"y\r"` 表示输入 y 并回车。提示变化或有人输入后需重新读取。密码请在图形终端输入。 |
| 软件包更新详情 | `omarchy-xp packages updates '{"details":true,"source":"Pacman","filter":"curl"}'` 或 MCP `run_action` 调用 `packages.updates` 并传相同参数。省略 source 和 filter 可查看所有来源。各来源的 items 包含 name、source、version、available，以及来源提供的 repository、description、downloadSize、installedSize 和 website。Flatpak 用提交号表示变化时，installedVersion 给出安装版本。检查各来源的 error 了解缺失的信息。省略 details 时返回原有的三列数组。 |
| 维护 | `packages.list` 支持按来源、安装类型和关键词筛选。`packages.change`、`packages.batch` 和 `packages.upgrade` 需要 `confirm: true`。批量提交 targets 中每项的 source、name 和可选 version。另有 `mole.settings`、`clamav.settings`、`clamd.settings`、`freshclam.settings`、`lifecycle.doctor`。`lifecycle.install` 和 `lifecycle.update` 需要 lifecycle 权限、已解锁的会话和 `confirm: true`，可传 `desktopOnly: true` 暂缓清理旧版开机画面。修改服务配置先取 revision 作为 expected。系统命令沿用本机账户的授权。 |
| 样本检测 | `clamav.reset` 恢复扫描选项默认值。`clamav.history` 的 view 可选 pending、quarantine、handled，省略时列出全部记录。`virustotal.hash` 只在本机计算 SHA-256。查询散列和上传完整样本分别授权，上传时再次核对摘要。服务密钥从进程环境 VT_API_KEY 读取。报告用 `virustotal.report` 按 id 查询。 |

操作目录中的 `session` 表示需要已解锁的桌面。离线时 `system.list` 和 `system.get` 仍可查询本机可读的 Omarchy 设置。依赖桌面服务的条目会标注不可用，`system.set` 需要解锁的 Omarchy 会话。没有显示服务器时，主题偏好通过 Qt Core 校验和保存，返回 `pending_session`，XP 下次加载时生效。已连接 XP 时由主任务栏应用设置，返回 `live`。遇到锁屏、多个候选会话或版本失配时停止，分别检查会话、`status` 与 `doctor --json`。

标记 `background` 的耗时操作可以用 `jobs.start`，例如 `{"action":"files.usage","arguments":{"path":"/absolute/folder"}}`。用 id 调用 `jobs.get`、`jobs.cancel`、`jobs.delete`。压缩包任务可用 `jobs.pause` 和 `jobs.resume`，状态从 `pausing` 变为 `paused` 表示工作线程已暂停。取消后核查已完成的项目。

LocalSend 接收使用后台任务 `localsend.receive`，指定已有目标目录 destination。用 `jobs.get` 查看 progress，核对来源、文件及大小后，把 id、offer 和 `confirm: true` 交给 `localsend.accept`，这一步也可传新的 destination。拒绝时将 id 和 offer 交给 `localsend.reject`。发送先用 `localsend.info` 核对设备和证书指纹。

### 接入 Agent

```bash
./luna install --agent-skill
omarchy-xp mcp --print-config
omarchy-xp mcp --allow theme --print-config --with-computer-use
```

两个 Skill 随主题发布。第一条命令把[无头操作](../skills/omarchy-xp/SKILL.md)和[图形操作](../skills/omarchy-xp-computer-use/SKILL.md)注册到 `~/.agents/skills`，升级和卸载沿用安装记录。后两条命令生成客户端配置，按需合并 `mcpServers`。最后一条需要可用的桌面操控工具和已解锁的 XP 会话。

MCP 使用标准输入输出，默认只读公开偏好与能力。按任务重复指定 `--allow`。普通偏好用 `theme`，可触发脚本或启动应用的规则用 `rules`，窗口、托盘和读取开始菜单用 `desktop`。激活菜单项另需 `menu`，它允许执行当前菜单配置的命令，包括会话电源操作和打开外部程序。其余范围有 `system`、`devices`、`files`、`network`、`transfer`、`security`、`packages`、`lifecycle`。`files` 可以读写账户可访问的文件，包含用户配置。范围只约束该 MCP 进程，具有本机终端权限的 CLI 使用当前账户权限。

用 `list_capabilities` 查看操作，传 name 查询参数结构。主题设置使用 `get_theme_settings`、`set_theme_setting`、`apply_config`、`reset_config`。其他操作用 `run_action`，例如 `{"action":"config.get","arguments":{"key":"windows.gap"}}`。实际画面、焦点和应用控件由 Cua 与 computer-use-linux 核对。

读取通知内容需 `desktop` 和 `notifications`，激活另需 `menu`。通过 `tailscale.help` 查看本机子命令，运行 `tailscale.tool` 需 `network` 和 `tailscale-tools`。ClamAV 扫描可用 report 指定新报告路径。用 `clamav.analysis` 预览脱敏文本，确认后把相同 evidence 和返回的 prompt 作为 expected 交给 `clamav.askAgent`。调用默认 Agent 需 `security`、`transfer` 和 `agent`。激活通知、运行 Tailscale 子命令和调用 Agent 均需传 `confirm: true`。

更新后重新连接 MCP，查询能力与版本。钩子根据本机 Hyprland 版本头与依赖版本预编译窗口插件。若合成器或其库已在运行期间被替换，下次登录后再加载新模块。遇到新的接口或 ABI 不兼容时，用 `omarchy-xp doctor --json` 查看诊断，待组件版本匹配后重建。

## Cua 桌面操控

### 双 MCP 协作

在已解锁的 XP 桌面上，分别安装原版 Cua Driver 和 computer-use-linux，继续用原包管理器维护。需要让支持 `~/.agents/skills` 的 Agent 自动发现[操作技能](../skills/omarchy-xp-computer-use/SKILL.md)时，从源码目录执行第一条命令。已安装 XP 也能用它追加注册。第二条命令启用后台输入，第三条启用可选的 Qt Widgets 自动适配。

```bash
./luna install --desktop-only --agent-skill
omarchy-xp cua --input auto
omarchy-xp cua --qt-keys auto
omarchy-xp computer-use --status
omarchy-xp computer-use --print-config
```

把最后一条命令输出的 `mcpServers` 条目合并到可信客户端。两条 stdio 连接分别启动官方程序，客户端需继承当前桌面的 PATH、Wayland、Hyprland、XDG 运行目录和 D-Bus 环境。重新加载技能后，可用 `$omarchy-xp-computer-use` 指定这套操作流程。源码和已安装主题的 `skills/omarchy-xp-computer-use/` 也可供其他客户端导入。

适配和验收时，从 [Cua 官方发行页](https://github.com/trycua/cua/releases) 选最新的 `cua-driver-rs-vX.Y.Z`，从 [computer-use-linux 发行页](https://github.com/agent-sh/computer-use-linux/releases/latest) 选最新正式版。Cua 仓库为多款产品共用，纯数字三段版本即使标为 Pre-release 也是正式版。核对 Linux 发行包的 SHA-256，显式指定两个可执行文件，用 `--status` 和 MCP 初始化结果核对版本与工具清单。

生成器优先找 mise 的 `pipx:cua-driver`、`npm:@avifen/computer-use-linux` 和旧包 `npm:@agent-sh/computer-use-linux` 的稳定入口，再查 PATH。用 `--driver PATH` 或 `--linux PATH` 指定程序。自动发现时缺少一端，输出仍可用的条目，诊断写到标准错误。软件更新后重新连接并检查工具清单，变更包名、路径或启动参数时重新生成配置。

| 用途 | 操作 |
| --- | --- |
| 现有应用 | 用 `list_windows` 核对 PID、标题和工作区。Cua 优先用控件令牌操作，按图操作时用目标窗口的最新截图和 `delivery_mode: "background"`。Linux 端可补充语义操作、后台按键和独立核验。 |
| 新应用 | `omarchy-xp computer-use --app 程序 参数` 为新进程指定 GTK 和 Qt 无障碍环境，首个窗口交给 Hyprland 放到 `xp-agent` 工作区。单实例应用可能转交已有窗口。 |
| 终端 | `omarchy-xp computer-use --terminal report7 --cwd "$PWD"` 打开独立 Ghostty 和 tmux。Linux 端按窗口或 TTY 用 `delivery: "background"` 输入中文，检查返回的 tmux 通道和终端内容。用不同短名并行工作。退出 Shell 后释放目录，脱离的 tmux 会话继续运行。 |
| 网页 | `omarchy-xp computer-use --browser https://example.org/` 启动独立访客窗口，按 Brave、Chromium、Google Chrome 顺序查找。在本机回环地址使用随机调试端口，Linux 端可用 `browser_tab` 指向唯一页面，在已聚焦的字段中输入。关闭浏览器后清理临时配置。 |
| 窗口布局 | `omarchy-xp computer-use --windows` 显示十进制 ID、PID、逻辑像素、工作区域和前台。用 `--workspace ID PID N` 静默移动普通后台窗口，浮窗可用 `--resize ID PID 宽 高` 和 `--move ID PID X Y`。每个命令都回读结果。 |

Cua 的 `launch_app` 可用 `{"name":"omarchy-xp","additional_arguments":["computer-use","--terminal","report7"]}` 发起上述启动操作。短命令交给 Hyprland 后，Cua 可能返回 `launch_handoff_timeout`。先复查窗口，避免重复操作。在 Hyprland 上让 Cua 处理后台指针。Linux 端的 `background.retry_to_continue` 在一次连接中可能只提示一次，后续无路由请求可能转到前台。严格后台任务遇到提示时停止使用有回退风险的投递方式。

**临时网页任务。** 只用 Cua 且允许前台开窗时，可在有受支持的系统浏览器（如 Arch 的 Chromium）的桌面调用 `browser_prepare`，参数为 `{"session":"web","allow_launch":true,"profile":{"mode":"isolated_new"}}`。用 `prepared_pid` 找到窗口，在同一会话依次调用 `get_browser_state`、`browser_navigate` 和页面操作。完成后调用 `end_session` 释放临时浏览器。Cua 0.82.1 即使指定后台投递，新窗口也可能获得焦点。需要保持前台或只用 Linux 端时，按上表启动 XP 访客窗口。XP 切换主题时向正在运行的访客浏览器刷新 Omarchy 策略。

**浏览器授权。** 调试端口在访客窗口运行期间可由本机程序访问。Cua 0.82.1 也可能要求先授权才能连接 XP 启动的 Brave 访客窗口。明确授权后用 `omarchy-xp computer-use --print-config --grant-existing-profile`。这项原生授权覆盖该 Cua 运行时可附加的已有浏览器配置，包括个人配置。给 `browser_prepare` 传同一 `pid`、`window_id`、`session` 和 `"strategy":{"kind":"existing_profile"}`。重新绑定并确认窗口精确匹配、允许写入，再获取标签页。

用 `omarchy-xp computer-use --status` 查看 `linux_pointer_routes`。`abs_pointer` 表示 Linux 端检测到可用的绝对指针设备，`portal` 需要用户授权 RemoteDesktop 和屏幕共享。`[]` 时用 AT-SPI 语义动作，`null` 时检查原版 `doctor`。Hyprland 上坐标点击会移动桌面指针。按 `screenshot` 的 `coordinate_width` 和 `coordinate_height` 换算原图坐标，先核对操作后的画面或控件状态，再发送下一步。

### 任务栏与桌面图层

在 Hyprland 上用 `hyprctl -j layers` 找到目标显示器的 `omarchy-bar`，用该层 PID 调用 computer-use-linux 的 `get_app_state`。大树用同一 `snapshot_id` 调用 `get_tree_page`，按名称、角色、`showing` 状态和父级定位。调用 `perform_action` 时只传当前 `snapshot_id`、`element_index` 和控件列出的 `action`，避免按 PID 聚焦图层。开始按钮用 `Toggle`，菜单项和设置页签用 `Press`，托盘图标用 `Toggle` 打开菜单。滑块支持 `Increase`、`Decrease` 和 `set_value`。弹出、翻页和写入后重新读树核实结果。

Cua 0.82.1 操作桌面图层时用 `get_desktop_state` 取得主屏幕截图。前台 `click` 指定 `"target":{"kind":"desktop","display_id":"primary"}`，右键加 `button: "right"`，双击加 `count: 2`。回执可能早于画面更新，重新取图核对结果，避免重复操作。设置窗口有焦点时，Cua 可用 `Ctrl+Tab` 逐页切换。罗技完整视图收起侧栏时，按「快捷设置」可重新显示页签。

### Qt Widgets 后台按键

默认关闭。启用 `omarchy-xp cua --qt-keys auto` 后，XP 在未显示的 `xp-key-check` 工作区创建临时 Qt 窗口，用所选原版 Cua 的 `run_steps` 定向发送 F6、Ctrl+K 和左方向键。测试程序必须按顺序收到这些按键，前台窗口、工作区和指针位置也要通过检查。仅测试进程使用临时配置。自定义驱动时，给自检、状态和生成配置命令传相同的 `--driver PATH`。

| 模式 | 范围 |
| --- | --- |
| `--qt-keys auto` | 根据 Hyprland 窗口开关和重载事件，选择使用同一套系统 Qt 6 Widgets、Wayland 客户端和平台插件的程序。 |
| `--qt-keys xp` | 限定为 XP 文件管理器可执行文件及其独立工具窗口。 |
| `--qt-keys off` | 撤销 XP 添加的名单项，清除自动适配偏好。 |

`--status` 中 `cua_qt_keys.status` 为 `ready` 表示当前环境通过了 XP 测试窗口的按键检查。`paths` 是 XP 添加的可执行文件路径，`--windows` 的 `xp_qt_listed` 标出对应窗口。第三方程序按实际加载库匹配，动作后仍要读取目标应用的结果。在隔离桌面上，FeatherPad 1.6.4 的隐藏窗口通过 Cua 独立工具完成了输入和光标移动，可见窗口通过 Live 批量编辑后由 computer-use-linux 读回了相同文本。

XP「我的电脑」支持后台 `Ctrl+L` 编辑地址、`Ctrl+K` 筛选、`Alt+Left` 后退、`Alt+Right` 前进和 `Alt+Up` 返回上一级。第三方应用可能接收普通按键却跳过窗口级快捷键。先核实目标字段，再发送文字。

Cua 的例外名单按可执行文件生效，使用相同配置的其他 Cua 连接也会读取。XP 文件管理器为 Syncthing 链接了 WebEngine，程序摘要与安装记录相符时可纳入后台按键名单。自动模式跳过第三方 Qt Quick 和 WebEngine 程序、XWayland、常见共享解释器、同一进程有多个已映射窗口的程序及无法确认运行库的实例。新程序要在输入插件启用后启动。程序内部焦点、对话框和自定义控件仍会影响按键结果。

XP 在 `$XDG_CONFIG_HOME/cua-driver/hyprland-apps.txt`（默认 `~/.config/cua-driver/hyprland-apps.txt`）管理一个标记区块，在安装记录中保存首次原文。保留原有条目、注释、换行及后续编辑。手动删除的受管路径会在本次启用期间排除。名单上限为 64 KiB。遇到链接、受损标记等归属不明的情况，XP 会提示并保留文件。

切离 XP、关闭输入、升级和卸载时撤销受管条目。切回或重新启用输入时按偏好恢复。Omarchy 更新、会话变化及窗口事件会触发检查，驱动、插件会话、测试程序或 Qt 库变化时重新测试。`paused` 表示暂停，`failed` 表示检查失败，`stale` 表示当前状态与记录不符。确认桌面已解锁、驱动版本和 v3 通道正常，再以原模式重试。

### 按应用选择后台操作

在 Hyprland 上，Cua 可以独立处理跨工作区点击、支持无障碍编辑的中文表单和已授权的浏览器页面。以下场景仍需按目标选用工具。

- **Qt 6** 在 `get_window_state` 中指定 `tree_format: "elements"`，用 `element_token` 和 `set_value` 替换文本。复选框操作后省略 `since` 重读 `selected`。优先用 Cua 的后台 `press_key` 或 `hotkey`。遇到 `client_drops_background_keys` 时，先找语义动作，仍需按键时可用 Linux 端的 `press_key`，Hyprland 通道要求 US 键位。
- **Ghostty** 在 Cua 0.82.1 的 Hyprland 后台文本通道上每次最多接收 4096 个 ASCII 字节。只用 Cua 输入中文时，在本任务通过 `--terminal` 创建的 tmux 中定向发送 `Ctrl+B`、`Shift+;`，截图确认命令提示符。把单行可打印文本转成 UTF-8 十六进制字节，例如用 `send-keys -H e4 b8 ad e6 96 87` 写入“中文”。发送一次 Enter 提交给 tmux，核对终端输入行，需要执行时再单独发送 Enter。用 Linux 端时可直接按窗口或 TTY 输入中文，核对 tmux 投递结果。
- **Brave** 的中文输入可用 Cua `browser_type`，通过 `value_readback` 核对字段。页面要收到方向键事件时，用 Linux 端的 `press_key` 指定 `browser_tab`，核对 `devtools-tab` 和页面变化。

XP 只在用户目录记录本次安装和可选技能。升级继承注册，卸载撤销受管副本，已有同名目录或后续修改会得到保护。切离 XP 会停用专属启动规则。独立应用和原版 MCP 的连接由使用者管理。Omarchy 更新和新登录会按安装记录补回缺失的启动规则，输入插件的兼容性检查见下文。新内核或桌面升级后可用 `--status`、Cua 的 `health_report` 和 Linux 端的 `doctor` 复核实际能力。

### 可选的 Cua Live

`omarchy-xp computer-use --status` 显示所选驱动版本（`cua_version`）、驱动是否声明 Live 支持（`cua_live_supported`）和当前输入插件状态（`cua_input_v3`）。连接后以实际工具列表为准。

**从 0.73.7 升级到默认列出分组工具的版本时，请重新生成配置并重连。** XP 会按清单给 `cua` 加上 `--legacy-mcp`，保留跨工作区的 `list_windows`、带参数的 `launch_app` 和其他独立工具。

如果 `cua_live_supported` 为真，还可以同时使用 Live。

```bash
omarchy-xp computer-use --print-config --cua-live
```

将输出的条目合并到客户端。除了 `cua` 和 `computer-use-linux`，客户端会用同一个官方驱动另开一条 `cua-live` 直连。两条 Cua 连接各自管理会话和令牌，`--grant-existing-profile` 仅授权 `cua`。仅需 Live 配置时可用 `omarchy-xp cua --print-config --live`，配合 `--driver PATH` 选择程序。要停用 Live，在客户端断开并移除 `cua-live` 条目。

- **当前可见窗口**用 Live 的 `apps` 列出并选择 PID，`computer` 观察窗口。每个 `view` 可提交一次，最多 12 步。用 `expect` 等待文字，用 `wait_for` 等待画面或窗口变化。中断后检查已完成的步骤。任务结束调用 `computer({"stop":true})`。支持资源订阅的客户端可查看 `cua://live/preview`，输入坐标始终取自本次操作视图。
- **匹配可见窗口**用 `omarchy-xp computer-use --windows --cua-live`，按 PID 和窗口 ID 将 Cua 的屏幕窗口清单与 Hyprland 配对。先看 `cua_live_candidate`，再用当前连接的 `apps` 和 `computer` 核实。若客户端显示 `_meta["ai.cua/live"]`，核对 `completed`、`unattempted` 和 `missing_receipt`，以应用读回为准。
- **其他工作区**优先用 `cua` 独立工具。0.81.1 和 0.82.1 的 `apps` 和 `--pid` 都要求可见窗口，实测 Hyprland 上的 Live 画面来源为 `sampled`。需要让新应用在当前工作区显示时用 `omarchy-xp computer-use --on-screen --app 程序 参数`。XP 请求首窗浮动并禁止初始聚焦，启动后核实焦点。普通 `--app` 默认使用 `xp-agent`。

### 直连原生 MCP

启用 XP 并解锁后，在桌面终端运行 `omarchy-xp cua --print-config`。若安装了多个 Cua Driver，加上 `--driver /path/to/cua-driver` 指定客户端实际使用的版本。将输出的 `command`、`args`、`env` 填入可信客户端的 stdio 连接。客户端直接启动官方 Cua，XP 生成配置后就退出。客户端需要继承当前 Hyprland 会话的 Wayland 和 D-Bus 环境。

如用 mise 管理 `pipx:cua-driver`，可用下列命令生成配置。配置指向官方包的稳定入口，mise 更新后重新连接 MCP 即可使用新版本。直接指向 `site-packages` 内部文件的旧配置可能随 Python 版本变化而失效。

```bash
omarchy-xp cua --print-config --driver "$HOME/.local/share/mise/installs/pipx-cua-driver/latest/bin/cua-driver"
```

驱动需要支持原生 Wayland 和 `mcp --direct`。配置仅为这个进程启用 `CUA_DRIVER_RS_ENABLE_WAYLAND=1`。Cua 本地守护进程的控制事件和共享内存图像传输由上游处理。XP 的直连使用标准 MCP stdio。

### 启用 Hyprland 原生输入

后台鼠标需要与当前 Hyprland 及依赖库匹配的可选 `cua-hyprland-plugin` 输入模块。XP 默认关闭此选项。选择一种方式启用后再启动目标应用。

- 运行 `omarchy-xp cua --input auto` 开启**自动恢复**。XP 优先使用已加载的模块或发行版加载器。缺少可用模块时，XP 从 Cua 官方发行页下载 0.82.1 插件源码，校验 SHA-256，以普通用户身份编译。源码和构建结果保存在 `~/.local/state/omarchy/luna-install/cua-plugin/`。首次构建需要网络、curl、支持 C++26 的 GCC、CMake、Ninja 或 Make，以及当前 Hyprland 的开发文件。
- 如需**手动加载**，在每次需要插件的图形会话中用 Omarchy 插件包提供的 `cua-hyprland-plugin-load` 加载，首次运行 `omarchy-xp cua --input on` 启用输入。

自动模式在 Omarchy 更新后根据本机软件包、Hyprland 和头文件的变化准备本地构建。更新替换了正在运行的 Hyprland 或依赖库时，注销后再登录。登录和切回 XP 时会重新检查当前会话、锁屏、ABI 和 v3 输入通道。用 `hyprctl -j cua:status` 查看状态。若新版接口与插件源码不兼容，待兼容的插件包或 XP 版本发布后再运行 `omarchy-xp cua --input auto`。

其他配置已启用的输入由原配置管理。切离 XP 后，主题钩子撤销 XP 启用的输入。运行 `omarchy-xp cua --input off` 关闭并取消自动恢复。卸载 XP 时清理受管钩子、偏好和本地构建。模块和停用的虚拟输入设备可以驻留到本次图形会话结束。

**直连的生命周期由 MCP 客户端管理。** 锁屏时插件拒绝输入。切换主题、停用插件或卸载 XP 后，Cua 本身的桌面和无障碍能力仍由客户端持有。需要 XP 在检测到锁屏、切出或卸载时结束整个连接，可选用受监管的 stdio 入口，命令为 `omarchy-xp`，参数为 `["cua", "--driver", "/path/to/cua-driver"]`。解锁或切回 XP 后在客户端重连。

### 操作与验证

连接后，客户端可以看到整张桌面并操作当前会话的第三方应用。**前台操作会移动鼠标、改变焦点，按键会发送给当前焦点。** 使用时让出鼠标和键盘。

1. 调用 `get_desktop_state`，从最新截图确认目标可见。开始菜单、任务栏等图层也在截图中。
2. 对 `click`、`drag`、`scroll`、`press_key`、`type_text` 使用 `{"target":{"kind":"desktop","display_id":"primary"},"delivery_mode":"foreground"}` 指定主屏幕，省略 `pid` 和 `window_id`。点击使用主屏幕截图坐标。弹窗出现或焦点改变后重新截图定位。
3. 操作后核对结果。Ghostty 批量输入中英文时可能丢字，可给 `type_text` 加上 `delay_ms=20`，提交前检查内容。

用 `list_windows` 找到窗口，把 `pid` 和 `window_id` 传给 `get_window_state`，可加 `tree_format="elements"` 和 `timeout_ms=6000`。支持 AT-SPI 的按钮可以用 `element_token` 在后台操作，如「我的电脑」的「新建标签页」。同进程有同名窗口时，先让其中一个切换目录再读。

启用 v3 后，`bring_to_front` 可以跨工作区激活目标。移动可见浮窗时用桌面 `drag` 拖动标题栏，允许拖边缩放时可拖右下角。后台坐标操作先读目标窗口截图，再传入窗口坐标和 `delivery_mode="background"`。后台按键要求应用绑定插件的虚拟输入设备。收到 `client_not_bound` 或 `client_drops_background_keys` 时，可改用控件操作。有些隐藏窗口截图会滞后，优先核对控件值或应用输出。

## 触控操作

在「触控和输入 → 触摸板」分别调整指针和滚动速度、轻点单击、双指右键、打字时停用、自然滚动、轻点拖动和拖动锁定。支持多指拖动时可选三指或四指，滑动即可拖动窗口、文件或文字选区。可用项随设备和 libinput 的能力变化。点击「恢复系统触摸板设置」清除本页覆盖值。
Luna 列表和通知区会自动校正触控板双指纵向滚动。通过 XP 桌面、开始菜单或继承主题环境的启动器新开的兼容 Qt 6 Wayland 应用，其标准 Qt Quick 列表也会自动启用校正。已运行的第三方应用需要完全退出后重新打开。沙箱或自带 Qt 的应用可能无法加载插件。切离 XP 后，插件从下一次手势起停用校正。

打开「开始 → Omarchy XP 主题设置 → 触控和输入 → 触控操作」，勾选「启用自定义触控操作」。首次开启时，三指按住后松开模拟单击中键，四指上滑打开开始菜单，四指捏合显示桌面，四指张开恢复当前工作区的最小化窗口。

点「添加规则」或选中已有规则，选择触发方式、修饰键、应用程序和执行操作，再点「保存规则」。可从正在运行的程序中选择应用，也可直接填写 Hyprland 窗口类名，留空适用于所有应用。例如，为浏览器设置「三指向右滑动 → 下一个标签页」。同一组合优先使用应用专用规则，选「自定义 → 使用系统原有操作」可给全局规则设置例外。

更改触发方式、修饰键或录制组合键后，编辑区会演示按键顺序、鼠标操作或触摸板手势。点「重播」可再看一次。开启「反转滑动方向」时，手势名称和箭头都按手指实际移动的方向显示。关闭系统动画后，预览改用静态示意图。[查看规则、标题栏和任务栏的演示动图](media/gestures-zh-CN.webp)

在规则列表中用上下方向键、Home 和 End 选择规则，Page Up 和 Page Down 翻页，按空格启用或停用。Insert 添加规则，Delete 删除选中规则，Ctrl+Z 或「撤销删除」恢复最近删除的一条。切换规则时保留带星号的草稿，按 Ctrl+S 保存当前一条，点「取消」放弃当前编辑。键盘组合与已启用的输入法快捷键冲突时，编辑区会提示更换组合。撤销删除时若遇到这种冲突，恢复的规则会暂时停用。

- 在「触控操作」中选择手势，执行操作选「窗口管理 → 窗口总览 (Exposé)」。手势结束后总览保持打开，单击窗口或按 Enter 确认，单击空白处或按 Esc 取消。也可在「标题栏手势」或「任务栏手势」中为标题栏、任务按钮或任务栏空白处的双指手势指定窗口总览。
- 触控板支持双指滚动、三至五指滑动、双指至五指捏合、张开和旋转，以及一至五指按住后松开。可识别的指法取决于设备和 libinput。系统映射为中键的三指轻点可通过「鼠标 → 中键」设置。标题栏和任务栏已有的双指手势优先。
- 鼠标支持左键、右键、中键、两个侧键和四向滚轮。左键绑定需要修饰键。键盘触发方式和「自定义 → 快捷键」都可点「录制」直接按下组合键。将一个键设为 Hyper 键，按住它时可用 Ctrl+Alt+Shift+Super 组合。
- 操作涵盖窗口分屏、工作区、鼠标单击、浏览器标签页、文本编辑、音量、亮度和媒体控制。也可以启动应用程序，或填入本地 Bash 脚本的绝对路径。浏览器和编辑操作向应用发送对应的快捷键。
- 在「触控和输入 → 手势识别」中调整按住时长和旋转角度，或开关「抬手前显示将执行的操作」。看到动作提示后，松手执行，按 Esc 取消。按住时长也适用于触屏标题栏，滑动距离、捏合幅度、停顿时间和反转方向与窗口手势共用。自定义规则保存在主题偏好文件中，关闭总开关可暂停全部规则。切出 XP 或卸载时，手势监听随窗口插件卸载。

## 窗口装饰与动画

![单击任务按钮，窗口与蓝色边框一起等比缩到任务栏，再次单击后展开到原位置](../alextjy.luna/frame/taskbar.webp)

- Luna 读取 Wayland 的窗口装饰协商结果。协商为服务端装饰的平铺和浮动窗口使用 Luna 标题栏，浮动窗口使用完整的蓝色边框。平铺窗口保留 4 像素外间距、2 像素内间距和 3 像素渐变边框。全屏、画中画和客户端自行绘制的控件由各自程序控制。部分 Chromium 窗口会保留标签栏内的关闭按钮。
- 单击当前窗口的任务按钮、标题栏最小化按钮或按 Super+M，窗口与边框会一起等比缩向该任务按钮。还原时从按钮展开到实际窗口位置。中途反向会从当前帧接续。开始菜单从底边滑入，随手栏从顶边滑入。关闭动画后直接切换。
- Luna 使用单击聚焦。前台窗口标题栏为蓝色，后台窗口为 XP 的蓝灰色。从任务栏激活普通窗口后，指针经过下方的最大化窗口时，普通窗口仍留在前台。
- 在同一工作区依次最大化多个窗口，从任务栏来回切换，每个窗口都保持最大化。选择「还原」只恢复目标窗口的大小。
- 新开、移入或激活普通浮动窗口时，它会显示在最大化窗口上方。将最大化窗口移入已有最大化窗口的工作区后，两个窗口都保持最大化。
- 从桌面或开始菜单启动应用，窗口从所选图标展开。找不到启动位置时直接显示窗口。窗口打开和关闭分别用 245 和 185 毫秒，最小化和还原分别用 195 和 255 毫秒。
- 开始菜单和随手栏整块滑入用 165 毫秒，滑出用 125 毫秒。启用悬停展开后，在菜单项上停留 400 毫秒可打开子菜单。选中命令后该行在 125 毫秒内淡出。首次悬停 500 毫秒后显示提示。
- 工作区分组为 Omarchy 设计，编号采用 Luna 的 `TaskBand.GroupCount` 字体和高亮色。切换主题时，钩子会恢复原有任务栏、Dock、窗口间距和装饰，合并使用 XP 期间的插件设置变更。

## XP 系统音效

Luna 用 PipeWire 的 `pw-play` 播放 26 个 XP 原版 WAV。事件包括桌面启动、锁定和解锁、关机画面、菜单命令、最小化和还原、通知、低电量、USB 插拔、文件夹导航、对话框和回收站清空。可在「主题设置 → 开始菜单和声音」中试听或关闭桌面事件音效。音量和静音跟随系统设置。

安装时在用户音效目录注册 `alextjy-luna`。系统提供 PyGObject 和可写的 `org.gnome.desktop.sound` 时，支持该设置的应用也会使用这套音效。切出主题或卸载时，脚本读取 `~/.local/state/omarchy/luna-sound.json` 恢复原方案，保留期间手动选择的其他音效主题。使用自带播放器和音频资源的应用由各自设置控制。

## 输入法自动切换

在「开始 → Omarchy XP 主题设置 → 触控和输入 → 输入法」勾选「启用输入法自动切换」。默认关闭。可选输入源来自 Hyprland 的键盘布局和 Fcitx5 当前分组，沿用 Omarchy 的 `Super + I`。点击任务栏的语言按钮切换到下一个输入源，右键切换到上一个。

- **输入法**　为未匹配的应用选择保持当前输入源、按应用记住上次使用的输入源，或固定到指定输入源。可在切换输入源、切换窗口或长按鼠标左键时显示提示。支持预览、调整时长和位置。应用提供文字光标位置时可跟随光标，其他情况跟随鼠标。
- **切换规则**　选择运行中的应用或填写 Hyprland 窗口类名，选好输入源后点击「保存规则」。例如让 `org.omarchy.terminal` 使用英文键盘，让聊天应用记住上次选择。勾选列表中的复选框可单独启用或停用规则。手动切换会一直生效到下次进入该窗口或匹配另一条规则。
- **网站和终端程序**　优先于窗口标题和应用规则。网站使用域名和可选的路径前缀，如 `example.com/docs`，包含子域名。Omarchy 网页应用按启动地址匹配，普通浏览器标签页需要浏览器通过 AT-SPI 提供当前网址。终端规则使用本地前台程序名，如 `nvim`。识别不到网址或同一终端进程有多个前台任务时，继续匹配标题和应用。窗口标题按包含的文字匹配，忽略大小写。
- **应用专用选项**　英文标点适用于通过 Wayland 输入法协议输入的文本框。正在组词或选字时，标点和翻页按键由输入法处理。功能键可选系统默认、标准 F1 至 F12 或媒体键。媒体键依次为屏幕亮度减、亮度加、窗口总览、应用菜单、键盘背光减、背光加、上一曲、播放或暂停、下一曲、静音、音量减、音量加。反向映射按键盘实际发送的媒体键识别。
- **输入法快捷键**　可录制组合键，也可轻按或双击修饰键。可以直接选定输入源、向前或向后切换、切回上次使用的输入源，或只显示当前输入源。

设置保存在 `~/.config/omarchy/luna-settings.json` 的 `inputSources` 中。记住的输入源只保留在当前运行的输入法组件内。关闭功能、锁屏或离开 XP 时组件退出。使用 Omarchy 自带的 Python GObject 绑定和 Luna 窗口插件，安装和卸载随主题完成。

## 智能 ABC·改

XP 默认使用云风的[智能 ABC·改](https://github.com/cloudwu/abcm)输入中文。进入 XP 时，主题在当前 Fcitx5 分组中启用 Rime，将 `luna_abcm` 放到 Rime 方案列表首位。保留直接键盘输入和其他输入源。已有日文等其他语言的默认引擎时，沿用原来的默认引擎。按 Super+I 或点击任务栏的语言按钮选用 Rime。

| 操作 | 输入示例 |
| --- | --- |
| 拼音选词 | 输入 `nihao`，按空格显示候选，再按空格输入「你好」。也可以按数字选词，用 `-` 和 `=` 翻页。 |
| 笔画筛选 | 在拼音或声母后加 1 至 8 的笔画码，如 `ni32`。只用笔画查字时先输入 `u`，如 `u32`。 |
| 以词取字 | 输入 `zhongguo` 后按 `[` 取「中」，按 `]` 取「国」，再按空格确认。 |
| 数字和临时英文 | 输入 `i123` 后按空格得到「一二三」。输入 `vhello world` 后按回车得到「hello world」。 |

在「主题设置 → 触控和输入 → 智能 ABC·改」调整简繁体、默认中英文模式、标点、每页候选数、笔画提示、个人词库、自动补全、编程关键词和切换键。「设置分区」可以用 JSON 编辑完整的 Rime 方案，包括拼写规则、标点表、按键绑定、识别规则、词典和引擎组件。方案标识 `schema_id` 和拼写索引 `prism` 固定为 `luna_abcm`，与已有方案分开。

点「应用」或按 Ctrl+S 保存并部署。点「撤销更改」放弃草稿，点「还原智能 ABC 默认设置」后再应用可恢复出厂设置。部署期间 Omarchy 会重新启动正在运行的 Fcitx5 服务。偏好保存在 `~/.config/omarchy/luna-abcm.json`。取消默认输入法勾选并应用、切离 XP 或卸载时，主题按 `~/.local/state/omarchy/luna-abcm.json` 恢复原分组和方案，保留个人词库及后续手动修改。切回 XP 时按已保存的偏好启用。

### Fcitx5 智能 ABC 皮肤

![「我的电脑」中输入 jing 时的竖排候选框](../alextjy.luna/fcitx5/preview.png)

切换到 XP 后，Fcitx5 ClassicUI 在白底上竖排显示候选字，浅蓝色标出当前项。使用右下角的箭头翻页。候选字和菜单使用 K1 的字体与间距。候选词、每页数量和行内预编辑由当前输入法引擎与应用控制。

切换时将原始 ClassicUI 配置和实际应用的值保存在 `~/.local/state/omarchy/luna-fcitx5.json`。离开 XP 时逐项恢复，保留使用期间手动修改的设置。

## XP 文件管理器

![「我的电脑」用幻灯片视图浏览照片，下方显示缩略图和文件操作](../alextjy.luna/files/preview.png)

切到 XP 后，「我的电脑」成为打开文件夹的默认程序。可从系统应用列表打开，桌面快捷方式选择器会略过已有的「我的电脑」入口。按 Super+Shift+F 打开主目录，按 Super+Alt+Shift+F 打开当前终端所在的目录。双击桌面上的「我的电脑」，上方显示收藏的路径，下方按物理硬盘显示设备和容量。

- 按 F1 可按类别查看导航、文件操作和标签页的快捷键。
- 按 Ctrl+T 新建标签页，或用中键点击文件夹、收藏路径、目录树或地址栏中的任一级目录。拖动标签可排序，Ctrl+Tab 和 Ctrl+Shift+Tab 前后切换。每页分别保留浏览历史、筛选、排序、选中项和滚动位置。中键点击标签或按 Ctrl+W 关闭，Ctrl+Shift+T 重新打开最近关闭的标签页。
- 在文件列表按 / 或 Ctrl+K 按名称筛选当前列表，可输入部分名称或 `*.webp` 这样的通配符。回车返回文件列表，Esc 清除筛选。
- 按 F3 或 Ctrl+F 搜索文件名和内容。「搜索位置」支持相对当前目录的路径、`~/` 和本地文件网址，也可以点文件夹图标选目录。搜索时可查看已检查的项目数和匹配数。在搜索栏按 Esc 停止搜索，空闲时按 Esc 返回文件列表。重新打开搜索栏可继续使用上次填写的条件。
- 左栏可直达「我的电脑」和「回收站」。拖动分隔线调整宽度，按 F9 收起或展开侧栏。通过「收藏」菜单添加或删除路径，「我的电脑」、左栏和开始菜单同步更新。在左栏上下拖动收藏路径，松开后开始菜单会按新顺序显示。首次使用时显示已有的 XDG 常用目录。
- 「我的电脑」按物理硬盘汇总分区和加密映射，打开时可选择已挂载的卷。设备优先显示卷标，系统卷没有卷标时显示为 Omarchy。其他设备可显示挂载目录名、本地磁盘或可移动磁盘。
- 开始菜单、桌面和资源管理器使用文件夹的原名。文档、下载、图片等目录优先按 XDG 路径匹配图标，其他目录按名称识别，例如 Projects、代码、Templates 和备份。
- 工具栏上的压缩包、LocalSend、Syncthing、DiskTree、Mole 和「加密与隐私」可左右拖动排序，重新打开窗口时沿用上次的顺序。窗口较窄时会收起部分文字，保留图标。
- 压缩包管理器、LocalSend 和 DiskTree 已内置。打开缺少的外部组件时，选择「是」会在窗口内安装并继续操作，选择「否」返回文件列表。Syncthing、age 和 VeraCrypt 通过 Pacman 安装，按提示输入管理员密码。Mole 使用独立的用户目录。
- 在顶部切换列表、平铺、分栏或分屏。分栏中单击目录，右侧新列展示下一级，左右方向键可沿目录层级移动。按 F10 查看完整菜单，或按 Alt 加菜单访问键直达相应菜单。右上角齿轮可展开和收起标准工具栏，已有的按钮顺序与显示偏好会保留。
- 「查看」菜单提供平铺、图标、列表、详细信息、缩略图和幻灯片。每个文件夹会记住自己的视图，也可以在「工具 → 文件夹选项」中统一设置。
- 在工具栏点「DiskTree」分析当前目录，也可以右键文件夹、收藏路径或硬盘。多卷硬盘会先让你选择挂载点。内置树图移植了 [DiskTree](https://github.com/tobi/disktree) 的布局算法，随文件管理器一起编译。默认按磁盘块统计，硬链接只计算一次占用，符号链接只计链接本身。可切换表观大小、文件数量和修改时间，或勾选「值得检查」查找缓存、同步历史和项目构建目录。
- 在树图中双击目录进入，Backspace 返回上层，右键在文件管理器中定位。按 / 筛选名称，按 [ 或 ] 调整层数，Ctrl 加滚轮缩放，中键拖动平移，Ctrl+0 复位。按空格标记，C 检查清单，确认后可移到回收站或永久删除。移到回收站后可在文件管理器中按 Ctrl+Z 撤销。
- 工具栏和右键菜单中的「Mole」调用 [Mole Linux 版](https://github.com/tw93/Mole/tree/linux#readme)，从 `PATH`、`~/.local/bin` 和 `~/.local/state/omarchy/luna-mole` 查找 `mole` 或 `mo`。清理、优化和项目清理的预演结果及操作历史直接显示在窗口内。目录分析、系统监视、应用卸载和其他交互命令在默认终端中运行。只有 `mo analyze` 接收所选目录或挂载点，清理范围由 Mole 自身的配置决定。
- 双击图片进入图片查看器，按左右方向键翻图。滚轮以指针为中心缩放，放大后按住左键拖动，双击切换适应窗口和 100% 显示。按住 Ctrl 再按加号或减号缩放，Ctrl+0 适应窗口，Ctrl+1 查看原大。Ctrl+R 向右旋转，Ctrl+Shift+R 向左旋转，旋转只对当前预览生效。「图片任务」可启动全屏放映，空格暂停，Esc 退出。
- 选中文件后右键点「图床上传」「体积压缩」或「格式转换」。也可以从工具栏或「工具」菜单打开[图床上传、体积压缩和格式转换](#图床上传体积压缩和格式转换)，再点「添加文件」。
- 选中文件按空格快速查看，再按空格或 Esc 关闭。支持图片、音视频播放与拖动进度、PDF 连续翻页和文本。DOCX、XLSX、PPTX、ODT、ODS、ODP 提取正文、单元格或幻灯片文字，复杂排版和嵌入对象需用办公软件查看。
- 在工具栏点「Syncthing」，或右键文件夹打开同步管理器。启动本机用户服务后，窗口显示该版本 Syncthing 提供的官方控制面板。设备、共享、版本控制、连接、日志和高级配置按官方界面操作。从文件夹进入时可将路径带入添加目录表单。需在本机回环地址启用管理界面。内嵌显示需要编译时具备 Qt WebEngine Widgets，也可在浏览器中打开。
- 工具栏「LocalSend」打开[局域网收发面板](#localsend-局域网收发)。选中文件或文件夹再打开，或右键「发送到 → LocalSend」，会直接进入「发送」。
- 单击地址栏中的任一级文件夹即可跳转，右键可以复制路径、在新标签页或终端中打开。单击空白处或按 Ctrl+L、Alt+D 编辑完整路径，回车跳转，Esc 取消。F4 展开地址列表，Alt+左/右方向键后退或前进，Backspace 向上一级。点击「文件夹」展开目录树。按 Ctrl+H 显示隐藏项目。
- 选中文件后可以剪切、复制、粘贴，或拖到文件夹、收藏路径和其他目录标签上。按住 Ctrl 拖放可复制，Shift 可移动，Ctrl+Shift 可创建快捷方式。Ctrl+Shift+C 复制选中项的完整路径，每项一行，未选中时复制当前目录。F2 重命名时默认保留文件扩展名，Alt+Enter 打开属性，Ctrl+Z 撤销可恢复的操作。
- 耗时的文件操作会弹出进度窗口，普通文件复制时显示已写入的大小，批量操作按项目计数。按 Esc 取消，已完成的可撤销项目仍可用 Ctrl+Z 恢复。复制替换同名文件时，原文件会保留到新副本写完。
- 属性页显示文件大小和占用空间，硬链接共享的磁盘块只计一次。文件夹会边扫描边更新文件和子文件夹数量，图片会显示像素尺寸。
- Delete 将所选项目移到回收站。点击左栏「回收站」可还原或清空。筛选时可还原选中项或全部筛选结果，清除筛选后才能清空回收站。Shift+Delete 确认后永久删除。

### 网络驱动器和文件选择器

点「分屏」可选左右、上下、两到四列、两到四排或四宫格。点「自定义分屏」可指定 2–64 个窗格，以及每行的窗格数。最后一行按剩余数量排列。单击窗格切换操作目标，按 F6 或 Shift+F6 在窗格间前后移动。跨窗格拖放默认移动，按住 Ctrl 拖动可复制。遇到同名文件按提示处理，Ctrl+Z 撤销可恢复的操作。

点左侧「网络驱动器 → 连接到服务器…」，选择 FTP、SFTP、WebDAV（HTTP 或 HTTPS）并输入服务器和路径。按提示输入密码。需安装相应的 GVfs 后端及 FUSE 服务。SFTP 需要 OpenSSH，Arch Linux 上的 WebDAV 后端由 `gvfs-dnssd` 提供。

在终端用 `rclone config` 配置 S3 后，选择「S3 / rclone」，再选远程名称和桶路径。挂载需要 FUSE，连接后像本地目录一样打开。

XP 激活时，使用 XDG Desktop Portal 文件选择接口的应用可以在 Luna 对话框中打开或保存文件、选择文件夹、按类型筛选及多选。可用按钮和选项由调用应用指定。使用自有对话框或直接调用工具包选择器的应用自行决定界面。切换主题或卸载会恢复先前的门户配置。

### 加密与隐私

在「我的电脑」中点工具栏的金色钥匙图标、打开「工具 → 加密与隐私 → 加密控制面板」，或运行 `~/.local/state/omarchy/luna-files/luna-files --privacy`。总面板显示三个工具的安装状态。选中文件或文件夹后，右键「加密与隐私」可直接选择下面的操作。桌面也提供相同的文件操作。

第一次使用缺少的组件时，确认后才安装。age 和 VeraCrypt 通过 pacman 获取。Cryptomator CLI 和桌面版按功能分别从官方发布页下载，校验后安装在当前用户目录。已有的可用程序优先。加密或添加文件后，原件保留在原处。

#### 文件加密 (age)

- **加密**。右键选择「文件加密 (age) → 用 age 加密…」。选择口令，或添加收件人公钥、身份文件和插件。可以使用 SSH 密钥、启用后量子保护或选择 ASCII 装甲。多选文件可逐个加密，也可和文件夹合并成一个 TAR 归档再加密。
- **解密**。双击 `.age` 或 `.age.txt`，选好输出路径。使用口令时留空身份列表，使用密钥时添加对应身份文件或插件。解密得到的 TAR 文件可双击浏览或解压。
- **密钥和检查**。在控制面板（`~/.local/state/omarchy/luna-files/luna-files --age`）生成传统或后量子密钥、保护身份文件、导出公钥。「检查」通过 `age-inspect` 显示文件头和大小估算。插件需在系统中可用。

#### 保险库 (Cryptomator)

- **新建与添加**。右键选「保险库 (Cryptomator) → 添加到新建保险库…」或「添加到已有保险库…」。新建时输入新的文件夹路径和密码。添加文件使用可写的 FUSE 挂载。创建空库可用「文件 → 新建 → Cryptomator 保险库…」。
- **解锁与锁定**。双击保险库目录、`vault.cryptomator` 或 `masterkey.cryptomator`。解锁后可从挂载目录复制出明文文件。要查看原始加密目录，右键文件夹选择在新标签页中打开。关闭文件窗口后保险库仍处于解锁状态，用完后在控制面板（`~/.local/state/omarchy/luna-files/luna-files --cryptomator`）选择保险库并点「锁定」。文件占用时先关闭文件再试。
- **挂载与管理**。原生面板支持本地密码保护的格式 8 保险库，可指定 FUSE 挂载点、只读模式、禁止执行程序，也可选择 GIO 或本机 WebDAV。用「Cryptomator 桌面版…」管理密码、恢复密钥和其他类型的保险库。由桌面版解锁的库在桌面版锁定。

#### 加密卷 (VeraCrypt)

在「我的电脑」中选择「工具 → 加密与隐私 → 加密卷 (VeraCrypt) → VeraCrypt 控制面板」，或运行 `~/.local/state/omarchy/luna-files/luna-files --veracrypt`。

- **打开加密卷**。在桌面或资源管理器双击 `.hc`、`.veracrypt`、`.vc` 或 `.tc` 文件。已挂载的卷会直接打开。其他扩展名或没有扩展名的文件，右键选择「加密卷 (VeraCrypt) → 用 VeraCrypt 挂载并打开…」。格式兼容性取决于本机 VeraCrypt 版本。
- **添加到新卷**。选中文件和文件夹，右键选择「加密卷 (VeraCrypt) → 添加到新建加密卷…」。确认保存路径和建议容量，选择加密算法、密钥派生和文件系统。按窗口中的 VeraCrypt 提示设置密码，再解锁新卷。只想创建空卷时，选择「文件 → 新建 → VeraCrypt 加密卷…」。
- **添加到已有卷**。右键选择「加密卷 (VeraCrypt) → 添加到已有加密卷…」。选中已挂载的卷并点「添加到此卷」，或选择容器文件或设备后点「挂载并添加」。文件会复制到卷的根目录，原件保留在原处。重名时可保留两者或跳过。卷仍挂载时可在资源管理器按 Ctrl+Z 撤销复制。
- **挂载与卸载**。控制面板可指定槽位、勾选只读、查看可用空间和卷属性。在「挂载选项」中可指定空文件夹作为挂载点、使用备用卷头或调整内核驱动选项。挂载时在 VeraCrypt 中设置 PIM、密钥文件和隐藏卷保护。用完后关闭正在使用卷内文件的程序，选中卷点「卸载」，也可确认后全部卸载。
- **维护加密卷**。「加密卷」和「工具」菜单支持自动挂载设备、挂载收藏卷、更改密码、PIM 和密钥文件、备份或恢复卷头、生成密钥文件、管理安全令牌及运行自检。点「打开 VeraCrypt…」进入官方窗口，使用隐藏卷和设备加密向导、管理收藏卷、运行基准测试或更改偏好设置。返回控制面板后按 F5 刷新。

### 图床上传、体积压缩和格式转换

「图床上传」支持一次添加多个文件。先打开「图床设置」，选择连接方式。

- **本机上传服务**使用已启动的图床服务，默认端口为 36677。访问密钥仅在当前窗口有效。留空图床标识和配置名称时使用服务默认值。
- **按需启动引擎**适合没有运行本机服务时使用。点击「配置图床」，按提示安装引擎，选择服务商并保存账号配置。引擎使用自己的用户配置。每批文件共用一个进程，结束后退出。

在「上传前处理」中勾选需要的操作。混选多种文件时，可以点列表中的文件，分别设置各类文件的参数。上传前可在「状态」列核对每个文件的处理方式。

| 勾选项 | 上传内容 |
| --- | --- |
| 都不选（默认） | 直接上传原文件。 |
| 体积压缩 | 支持的图片、音视频和 PDF 默认保留各自格式，也可逐个压成 ZIP 或 7z。其他文件可选 ZIP 或 7z。 |
| 格式转换 | 转到指定的目标格式。已是目标格式的文件直接上传。 |
| 体积压缩和格式转换 | 按目标格式支持的质量和尺寸设置，一次生成上传副本。已是目标格式的文件仍执行压缩。 |

点「上传」后逐项处理，图床决定可接收的类型与大小。转换格式可能增大文件，音视频可选「体积优先」。处理失败或格式不支持的文件会留在列表里。完成、失败或取消后自动清理临时副本。PDF 分页输出请先用「格式转换」保存到本地，再选择要上传的页面。

成功的网页链接按列表顺序自动复制，每行一个。选中结果行可查看完整链接或错误。部分失败时可以调整参数，再点「上传剩余文件」，跳过已取得链接的项目。取消会停止后续处理，已经送达的文件由图床管理。

「格式转换」支持批量处理。混选图片、视频、PDF 等文件时，点列表中的文件或切换类型下拉框，分别设置「目标格式」。在「状态」列核对转换方向，点「开始转换」。已是目标格式和无法转换的文件会跳过。转换默认保留原始尺寸，文件沿用原名，例如 `旅行.png` 转为 `旅行.webp`。

「体积压缩」也可以按类型设置格式和质量。点「开始压缩」后，副本名称加 `-compressed`。两种工具都把副本保存在原目录，重名自动编号，取消时保留已完成的副本。

| 文件类型 | 可用操作 |
| --- | --- |
| 图片 | 输出 JPEG、WebP、PNG、AVIF、HEIC、TIFF、BMP、GIF 或 PDF。可限制最长边，动图只取第一帧，JPEG 使用白色背景。常用格式直接使用 Qt，其他格式按需调用 ImageMagick，HEIC 和 AVIF 可按提示补齐 libheif。 |
| 视频、音频 | FFmpeg 输出 MP4、WebM、MKV 或 MOV，保留第一条画面和音轨。「格式转换」输出 MP4、MKV、MOV 时，选「质量优先」和「原始尺寸」可优先直接封装，编码不兼容时自动转码。可提取 MP3、M4A 或 WAV，音频还可转为 Opus、Ogg 或 FLAC。 |
| PDF | Ghostscript 压缩 PDF，导出 TXT、DOCX，或在本地生成按页编号的 PNG、JPEG 图片文件夹。提取文字依赖文档中的文字层。 |
| 文档、表格、演示文稿 | LibreOffice 按类型导出 PDF、DOCX、ODT、RTF、TXT、XLSX、ODS、CSV、PPTX 或 ODP。CSV 仅导出当前工作表。 |
| 任意文件 | 用「体积压缩」逐个生成 ZIP 或 7z。要把多个文件放到同一压缩包，请用「添加到压缩包」。 |

### 压缩包管理器

- 在桌面或资源管理器选中文件和文件夹，右键选择「添加到压缩包…」设置名称、保存位置、格式和压缩等级，或直接创建同名 ZIP、7z。工具栏「解压缩」在选中项目时打开创建窗口，未选择时打开已有压缩包。
- 在桌面或文件管理器选中文件和文件夹，右键选择「添加到压缩包…」设置名称、保存位置、格式和压缩等级，或直接创建同名 ZIP、7z。工具栏「压缩包」在选中项目时打开创建窗口，未选择时打开已有压缩包。
- 可创建 ZIP、7z、TAR、TAR.GZ、TAR.BZ2、TAR.XZ、TAR.ZST 和 TAR.LZ4。压缩等级从「快速」到「最高」，ZIP 和 7z 还可选「仅存储」。TAR 仅打包。勾选「压缩完成后测试」会在保存前读取并校验压缩包。
- ZIP 和 7z 支持 AES-256。在「密码」或「密码和分卷」页输入并确认密码即可加密文件内容，至少需包含一个非空文件。7z 可勾选「加密文件名」和「创建固实压缩包」。设置分卷大小后，直接写入 `.7z.001`、`.7z.002` 等文件。将所有分卷放在同一目录，从第一卷打开或解压。
- 双击压缩包浏览目录，按 Ctrl+F 查找，按 F5 刷新。在搜索框按回车定位到首个匹配项，按 Esc 清除搜索并恢复原来展开的目录。在文件列表按回车可展开或折叠文件夹、预览选中的文件。「测试」会读取压缩包并检查数据。
- 可向单卷 ZIP、7z 和 TAR 系列压缩包拖入文件或文件夹，按 F2 重命名，按 Delete 删除。添加同名项目时可以确认合并目录并替换同名文件，包里独有的文件会保留。
- 编辑 ZIP 和 7z 时会尽量复用原压缩数据。修改固实压缩包时，部分数据块可能需要重压。编辑 TAR 系列或向使用中文等非 ASCII 密码的 ZIP 添加文件时，引擎会边读边写。保存前会校验新包，成功后原包移入回收站。
- 进度窗口显示正在处理的文件、速度和当前阶段的预计剩余时间，可暂停、继续或取消。压缩时如果检测到源文件发生变化，会停止保存并提示文件名。
- 也能浏览和解压 RAR、RAR5（含加密包）、ZIPX、CAB、CPIO、LHA、AR、TAR.LZ、TAR.LZMA，以及单文件 GZ、BZ2、XZ、ZST、LZ4、LZ 和 LZMA。
- 右键一个或多个压缩包，可选「解压文件…」指定目录、「解压到此处」或分别解压到同名文件夹。在管理器中按 Ctrl 多选文件和子目录可只解压所选内容。遇到同名项目时默认保留两者并编号，也可跳过或替换同名普通文件。文件管理器内可按 Ctrl+Z 撤销创建、修改或解压。

XP 启用时，「我的电脑」会注册 Cryptomator 保险库、VeraCrypt、TrueCrypt 卷和 ZIP、7z、RAR、TAR 系列等压缩格式的系统文件关联。切出 XP 或卸载时，主题钩子撤销文件夹、保险库、加密卷和压缩包关联，保留期间手动更改的默认程序，停止 LocalSend 后台接收，恢复原有快捷键，并撤销 Luna 注册的 `org.freedesktop.FileManager1` 服务。已有用户级同名服务优先。资源管理器保存在 `~/.local/state/omarchy/luna-files/`，切换主题无需重新编译。

文件管理器使用 Linux 的真实挂载路径、符号链接和回收站。Windows 专用的外壳扩展、注册表和控制面板由原系统提供。Omarchy 4.6.1 的 `omarchy launch files` 命令直接指定 Folio，使用该命令的入口仍会启动 Folio。

### LocalSend 局域网收发

- **后台接收**。登录 XP 或切回 XP 时，LocalSend 自动在后台启动。关闭资源管理器和面板后，收到文件请求仍会弹出独立窗口。在「接收」页点「停止」会记住暂停状态，点「启动」恢复接收。
- **让其他设备收藏本机**。在对方的 LocalSend「发送」页选这台电脑并添加收藏，也可用本机「接收」页显示的 IP 和端口手动添加。升级前收藏过旧的临时身份时，删除旧条目再添加一次。之后重启或改名会沿用同一指纹。
- **发送**。添加或拖入文件和文件夹，输入文本，或粘贴剪贴板中的文件、图片和文字。双击待发文本可编辑。文件夹保留相对路径，跳过内部符号链接，每批最多 4096 个文件。选择附近设备，或点「输入 IP」填写 IPv4、IP:端口或同网段的 `#编号`。勾选「多设备」可依次发送给多个目标。对方要求 PIN 时按提示输入。
- **收藏**。选中 HTTPS 设备后点「收藏设备」。核对证书后，带星号的设备会排在前面，离线时仍会显示。「编辑」可设置本机备注或改地址，换地址时会再次核对指纹。对方重置身份后需重新收藏。
- **接收请求**。默认每次询问。弹窗中可勾选、重命名、临时更换保存目录或拒绝。默认保存到下载目录，同名文件自动编号。单条短文本可直接复制。「历史」能打开文件、定位目录、查看消息、复制路径或移除记录。清空历史会保留接收的文件。
- **自动接收收藏设备的文件**。先在本机「发送」页收藏对方，再到「设置 → 快速保存」选择「仅已验证的收藏设备」，点「应用」。对方通过 HTTPS 证书验证后，弹窗直接显示进度并自动保存，可以随时取消。其他设备和文本预览仍需确认。目录不可写或空间不足时，可在弹窗里改选位置。勾选「接收完成后自动关闭」后，窗口会短暂显示结果再关闭。
- **浏览器收发**。从「接收」点「通过链接接收」，或在「发送」选好内容后点「通过链接分享」。选择局域网地址，复制链接或扫码（二维码使用本机 `qrencode`）。浏览器可能要求确认自签名证书。分享时可设下载 PIN，上传遵循接收 PIN。默认逐次确认，关闭分享窗口后链接失效。
- **设置**。调整保存目录、接收 PIN、快速保存、历史、自动关闭、浏览器授权、SHA-256 校验、设备名称和型号、端口、网卡、发现超时、加密和多播组后点「应用」。设置了接收 PIN 时，收藏设备也要先输入 PIN。局域网默认用 UDP 53317 和 `224.0.0.167` 发现设备，以 HTTPS 在 TCP 53317 传输。修改端口或多播组后，其他设备也要使用相同设置才能自动发现。

设备身份、偏好、收藏和最近 500 条接收记录保存在 `$XDG_CONFIG_HOME/alextjy.luna/localsend/`（默认 `~/.config/alextjy.luna/localsend/`）。`identity.pem` 含本机私钥。使用「恢复默认设置」后点「应用」可重置收发偏好。若需要彻底重置本机身份，先切离 XP，再移走该目录，切回后重新收藏设备。

## XP 欢迎屏幕

![XP 蓝色欢迎屏幕，顶部显示时间和日期，左侧为 Omarchy 标志，右侧为飞机头像和密码框](../alextjy.luna/lock/preview.png)

`./luna install` 会随主题启用欢迎屏幕。切换到其他主题时自动恢复 Omarchy 原生锁屏，切回 `omarchy-xp` 时重新显示 XP 布局。锁屏和开始菜单共用头像，默认显示飞机。更换开始菜单头像后，下次锁屏会显示新头像。

欢迎屏幕顶部显示本地时间和日期。密码框、指纹识别和验证服务沿用 Omarchy 的实现。可直接输入密码，按回车或单击绿色箭头解锁。Esc 和 Ctrl+U 可清空输入。蓝色问号显示输入提示，左下角的「关闭计算机」会提示先解锁再关机。

升级时，若使用中的锁屏组件、任务栏界面代码或预览库有变化，安装器会自动重启一次 Omarchy Shell，再检查锁屏服务和任务栏响应。在已解锁的桌面可用 `omarchy-shell lock preview` 预览，单击任意位置退出。

### Android 手机应用

Android 12 及以上使用同一个 Omarchy XP 应用（包名 `io.github.alextjy.omarchyxp`）。首页有「随行锁」「随手栏」「远程桌面」三个入口。只有随行锁需要蓝牙权限。

**从 1.7 或更早版本迁移**

1.8 更换了包名，Android 会单独安装新版。先在旧版随手栏点条目旁的 ⋮，选择「导出」，再到新版对应分区点「导入」。使用随行锁时，先停止旧版连接，在电脑上解除旧绑定，再用新版重新绑定并核对指纹。确认数据和绑定后再移除旧版。新版电脑端的 ADB 操作连接新版随手栏。

在仓库根目录运行 `bash android/build.sh`。需要 JDK 17 或更高版本、Android SDK Platform 35、Build Tools 35.0.0 和 `zip`。设置 `ANDROID_HOME` 指向 SDK 目录，按需设置 `JAVA_HOME`。把 `android/build/omarchyxp.apk` 复制到手机安装。保留本机的 `android/build/debug.p12`，以后用同一签名覆盖升级。

### Android 手机遥控

1. 电脑和手机连上 Tailscale，允许手机经 Tailscale 访问电脑的 TCP 47931 端口。电脑需要 Tailscale 命令行和已解锁的 XP 桌面。支持 `tailscale0` 网卡和用户态网络，两种模式都使用电脑的 Tailscale IPv4 地址。手机需允许 Omarchy XP 使用 Tailscale VPN。
2. 在电脑「主题设置 → Android 手机」点「允许手机遥控」。打开手机「Omarchy XP → 远程桌面」，两分钟内输入电脑显示的 Tailscale IPv4 地址和八位一次性配对码，点「连接」。五次失败或超时后，在电脑重新开启遥控。
3. 在「窗口」点选标题可跨工作区切换或恢复最小化窗口。右侧数字表示工作区。打开「应用」点选 XP 桌面上的应用快捷方式即可启动，添加和移除快捷方式会同步更新抽屉。
4. 进入「桌面」才开始传送当前焦点所在显示器的画面。轻点单击，长按右键，单指拖动，双指滑动滚屏。点「键盘」发送文字、回车、退格、Tab 或 Esc。画面和指针需要 Wayland 采集和虚拟指针权限，键盘输入需要电脑上的 `wtype`。

手机进入后台会暂停连接。五分钟内返回原页面可恢复，网络中断后可点「重新连接」。手机点「断开」、电脑点「结束遥控」或电脑锁屏会结束授权。手机保存上次使用的电脑地址，重连凭据只在内存中保存。剪贴板同步需在随手栏单独开启。

在已解锁的 XP 会话运行 `omarchy-xp remote list`，或用 MCP 的 `run_action` 调用 `{"action":"remote.list","arguments":{}}`。列表、切换和启动需要 `desktop`、`files` 权限。其余操作还需要 `devices`、`network`、`security`、`transfer`。

| 操作 | 参数和结果 |
| --- | --- |
| `remote.list`、`remote.focus`、`remote.launch` | 读取 `windows` 和 `apps`。将当次窗口或应用的 `id` 传给对应操作。目标已关闭或快捷方式已移除时重新读取。 |
| `remote.start`、`remote.status`、`remote.stop` | 明确授权后执行 `omarchy-xp remote start '{"confirm":true}'`。等待期间返回 `address` 和 `code`。用 `status` 查看连接状态、对端地址和画面状态，用 `stop` 结束授权。 |
| `remote.view` | 手机已连接时传 `enabled` 开关画面。返回的 `frame` 标识本次共享，切换显示器或重开画面后重新读取。 |
| `remote.pointer`、`remote.type` | 画面就绪后传当前 `frame`。指针还需从左上角起算的整数 `x`、`y`（各 0–10000）与 `kind`（`tap`、`right`、`press`、`move`、`release`、`up`、`down`）。键盘传 `text`（最多 512 个 UTF-16 单元）或 `key`（`Return`、`BackSpace`、`Escape`、`Tab`）。 |

### Android 随手栏

打开「Omarchy XP → 随手栏」。随手栏独立使用应用私有目录，蓝牙配对只用于随行锁。卸载应用前请导出需要保留的内容。

- 在「笔记」或「待办」点「新建」，填写标题与内容，点「保存」。待办可逐项添加、勾选，也可打开「编辑 Markdown」修改原文。其他入口改过同一条目时，可以另存副本。
- 从其他应用分享一段文字或单个文件到随手栏，选择目标分区。也可以在「剪贴板」点「新建」后粘贴。清单只显示主动保存的片段。点条目旁的 ⋮ 可复制、加入收藏、移回剪贴板列表、分享、导出或删除，具体操作随分区变化。
- 先切换到目标分区，点「导入」选择一个文件。「文件」保存原始副本，重名时自动编号。文字分区接收最多 2 MiB 的 UTF-8 文本。与桌面交换时，笔记、待办的 Markdown 放在 `Notes/`、`Tasks/`，标题用 `# 标题`，待办用 `- [ ]`、`- [x]`。收藏用 `Clipboard/*.txt`，普通文件放在 `Files/`。复制到系统剪贴板的文字上限为 128 KiB。

**通过 Tailscale 同步剪贴板**

1. 在手机和电脑上连接 Tailscale，允许手机通过 Tailscale 访问电脑的 TCP 47652 端口。电脑需开启随手栏的「剪贴板」和 Omarchy 剪贴板历史。两端保持解锁。
2. 点电脑随手栏「剪贴板」顶部的 ⇄。在手机「随手栏 → 剪贴板」打开「通过 Tailscale 同步剪贴板」，在两分钟内输入电脑显示的 Tailscale IPv4 地址和八位配对码，点「连接」。
3. 连接后双方只同步新复制的纯文本，每次最多 128 KiB。系统标记为敏感的内容会跳过。收到的文字会替换当前剪贴板，电脑按 Omarchy 的设置保存历史。离开手机随手栏、锁屏、断开或在任一端关闭同步后，再次使用需重新配对。

CLI 运行 `omarchy-xp phoneShelf syncClipboard '{"enabled":true}'`，配对时返回 `pairing.address` 和 `pairing.code`。用 `omarchy-xp phoneShelf clipboardStatus` 查看 `phase`（`off`、`starting`、`pairing`、`connected`、`failed`）。传 `{"enabled":false}` 可停止或取消配对。MCP 用 `run_action` 调用 `phoneShelf.syncClipboard`、`phoneShelf.clipboardStatus`，授权 `desktop`、`network`、`devices`、`files` 和 `transfer`。

**用 ADB 管理手机随手栏条目**

电脑端需要已授权的 `adb`，多台设备时设置 `ANDROID_SERIAL`。解锁手机并让随手栏保持前台。CLI 使用 `omarchy-xp phoneShelf list '{"kind":"notes"}'`，MCP 使用 `omarchy-xp mcp --allow devices --allow files --allow transfer` 和 `run_action`，例如 `{"action":"phoneShelf.list","arguments":{"kind":"notes"}}`。本机有桌面会话时也检查锁定状态。

| 操作 | 参数和结果 |
| --- | --- |
| `phoneShelf.list` | `kind` 可选 `notes`、`tasks`、`files`、`clipboard`、`favorites`。可传 `search` 查标题、文件名或片段文字。操作已有条目时传回 `kind`、`name`、`version`。 |
| `phoneShelf.read`、`phoneShelf.save` | 读取或保存文字条目。`save` 传 `kind` 和 `body`，笔记、待办还需 `title`。省略 `name` 与 `version` 新建，编辑时两个都传。 |
| `phoneShelf.import`、`phoneShelf.export` | `import` 传 `kind` 和电脑文件绝对路径 `path`。`export` 传条目标识与电脑上尚未占用的绝对路径 `path`。 |
| `phoneShelf.favorite`、`phoneShelf.copy`、`phoneShelf.share`、`phoneShelf.delete` | 传条目标识。收藏另传 `enabled`，关闭后移回剪贴板列表。复制写入手机剪贴板，分享调出手机系统选择器，删除须明确确认并传 `confirm: true`。 |

### Android 随行锁

电脑需要 BlueZ、开启的蓝牙适配器和 BLE 外设广播能力，手机需要 Android 12 或更高版本。电脑端由 `./luna install` 随欢迎屏幕安装。

1. 在系统蓝牙设置里配对电脑与手机，核对系统配对码。在电脑上打开「Omarchy XP 主题设置 → Android 手机」，点「绑定手机」。两分钟内打开手机上的「Omarchy XP → 随行锁」，允许访问附近的设备，选择这台电脑并点「启动连接」。手机会通过前台服务维持连接，可从通知或应用中停止。
2. 两端显示相同的四组公钥指纹后，在电脑点「指纹一致，确认绑定」。笔记本新绑定时默认选择「合盖锁屏，开盖时手机在附近就自动解锁」，其他电脑默认关闭。已有绑定可在本页切换模式。若一直等待读数，请检查两端蓝牙、选中的电脑和系统配对提示。连接需要支持加密认证的 BLE 链路和至少 167 字节的 ATT MTU。
3. 坐在常用位置，按平时的方式携带手机。等读数稳定后点「用当前位置校准」。按「−3 dB」可放宽识别范围，按「+3 dB」要求手机信号更强。
4. 在合盖模式下，合盖立即请求锁屏，手机离线时也会锁屏。开盖或随开盖从睡眠恢复后，电脑在 30 秒内重新验证绑定手机。连续三次信号达标且持续至少三秒就自动解锁，手机可以熄屏，无需移动鼠标。超时、手动锁屏、单独睡眠或开始输入密码后，使用原来的密码或指纹。开机登录和磁盘解锁沿用系统流程。

在已解锁的 XP 桌面运行 `omarchy-xp nearby 操作名`。MCP 用 `omarchy-xp mcp --allow devices --allow security` 启动，调用 `run_action` 时传 `action` 和 `arguments`，例如 `{"action":"nearby.status","arguments":{}}`。

- 完成系统蓝牙配对后运行 `omarchy-xp nearby pair`，两分钟内用 `omarchy-xp nearby status` 查看信号。核对手机与 `display` 的四组指纹，确认一致后用完整的 `candidate` 替换下例中的值，运行 `omarchy-xp nearby trust '{"fingerprint":"完整候选指纹","confirm":true}'`。候选改变或读数过期时重新核对。
- `omarchy-xp nearby mode '{"mode":"lock","confirm":true}'` 选择仅锁屏。其他值为 `off` 关闭、`lid` 合盖、`touch` 回来后操作解锁、`auto` 回来后自动解锁。
- 关闭模式可用 `preview` 预览两分钟。信号稳定后用 `calibrate` 校准，或用 `adjust '{"delta":3}'` 调整 ±3 dB，`threshold '{"near":-61}'` 设置 −85 到 −35 dBm 的整数阈值。`status` 显示返回阈值 `near` 和离开阈值 `far`。
- `cancel` 结束配对或限时预览，`forget '{"confirm":true}'` 解除绑定。主题快照排除手机授权。

手机启动时会主动连接电脑。直连 12 秒无响应后会重试，交替使用最长 45 秒的后台等待和直连。如果显示「未找到随行锁服务」，请在电脑重新开启绑定窗口或检查已绑定的随行锁模式。如果显示「正在等待电脑验证请求」，蓝牙通知已订阅成功。

如果持续停在「正在订阅蓝牙通知」，请检查两端配对弹窗。电脑上显示已绑定表示指纹已保存，当前连接是否可用要看信号读数。若提示蓝牙身份认证失败（ATT 0x05），先保持手机蓝牙和连接服务开启，等待自动重试。只有反复失败且始终无法获得读数时，才考虑停止连接，在两端的系统蓝牙设置中取消这台设备的旧配对，再重新配对并核对两端数字。重新开启电脑绑定窗口后，在手机上启动连接。

实测时先选择「离开时锁屏」，等电脑显示「正在检测离开。」在手机上关闭蓝牙，电脑保持空闲，检查失联锁屏。恢复蓝牙后，手机前台服务会重新连接。用密码或指纹解锁，检查电脑恢复信号，再分别试移动指针或按 Esc 解锁和自动解锁。每次断开通知后，手机须重新提供连续读数。手动锁屏后即使手机靠近也应要求正常验证。卸载会删除手机密钥和本地随手栏数据。重装后须重新核对指纹并绑定。

手机约每两秒测量一次蓝牙信号。如果选择离开时锁屏，连续三次达到返回阈值且持续至少三秒后，电脑开始检测离开。信号中位数降到离开阈值并持续八秒，或二十秒没收到有效读数，电脑空闲满五秒后锁屏。停止手机连接也会触发失联计时。回来后同样要连续收到强信号，选择移动指针或按键解锁时，操作后五秒内还要收到新的有效读数。

电脑只保存手机公钥的 SHA-256 指纹、模式和阈值。私钥由 Android Keystore 保管。RSSI 会受人体、桌板、显示器和天线朝向影响。手机留在桌旁或信号被中继时，别人也可能打开会话。在共用环境可选择仅锁屏。

切出 XP 时检测暂停，切回时按已保存的偏好恢复。卸载 XP 会移除电脑端服务，主题偏好会保留。要撤销手机授权，先点「解除绑定」，再停止手机连接。系统蓝牙配对和手机应用分别在各自的系统设置中管理。更换手机或重装手机应用后须重新绑定。

## 鼠标指针

切到 XP 时 Hyprland 会加载内嵌的鼠标指针，切到其他主题时恢复原来的指针。自行绘制指针的应用可能沿用自己的样式。[浏览 Xcursor 文件](../alextjy.luna/Omarchy-XP/)

![Windows XP 的 15 种默认指针，上排放大三倍，下排为原始大小](../alextjy.luna/Omarchy-XP/preview.png)

这 15 种指针沿用 XP 默认方案的位图和点击热点。单独的沙漏表示忙碌，箭头旁的小沙漏表示后台工作。Xcursor 文件包含 24、48 和 72 三档尺寸，对应 Omarchy 默认设置下的 1、2 和 3 倍显示。

阴影已合成到指针图像中。XP 的文本指针和十字线会随背景反色，在 Xcursor 中用黑色细线加浅色轮廓保持对比度。

## 终端配色

![Bliss 壁纸上的 foot 窗口，展示深蓝背景、十六种 ANSI 颜色、蓝底白字选区和琥珀色光标](../alextjy.luna/terminal/preview.png)

通过 `./luna install` 安装或更新后，Ghostty、Kitty、foot 和 Alacritty 会随 `omarchy-xp` 自动换色，切走时跟随新主题。自定义过终端配置时，请保留 Omarchy 默认的主题文件引用。已打开的 foot 窗口和 tmux 会话会先收到桌面的浅色配色，随后由 Luna 切换到深色。

深海军蓝背景 `#0B162B` 搭配浅蓝白正文 `#E1EBFF`，选区沿用 XP 的 `#316AC5` 蓝底白字。光标用琥珀色，目录、成功提示和错误信息分别用天空蓝、草绿和珊瑚红。图中的命令输出为配色演示。

## 颜色和字体

| 界面 | 配色 |
| --- | --- |
| 文档和列表 | 白底深色字，选中行用浅蓝底，左边的蓝线指示当前位置 |
| 面板和对话框 | 随手栏与辅助面板用米黄底，主窗口用蓝色窗框和白色内容区 |
| 开始菜单 | 左列显示 Omarchy 菜单，浅蓝右列显示「我的电脑」收藏路径 |
| 任务栏 | 蓝色任务按钮配白字，浅蓝通知区配白色状态图标，米黄色弹窗配黑字 |
| 提示和通知 | `#FFFFE1` 淡黄底黑字 |

K1 正文默认 15 像素。拉丁文字用 Inter，简繁中文优先匹配对应地区的 Noto Sans CJK。地址和等宽数据使用 JetBrains Mono，长文使用 Noto Serif 与 Noto Serif CJK。组件库内附 Inter、JetBrains Mono 和 Noto Serif。地区字体、Liberation、Carlito、Caladea、Noto Color Emoji、Noto Sans Symbols、Noto Sans Math 与 Symbols Nerd Font 按本机可用性匹配。[字体顺序](../k1/fonts/families.json) · [字体许可](../k1/NOTICE.md)

在默认 Fontconfig 环境中，Hyprland 启动的新程序会继承主题字体配置，切换主题时恢复。已有进程、自带字体的界面、使用独立启动环境的应用和第三方自绘控件由各自程序控制。

## 壁纸

在「开始 → Omarchy XP 主题设置 → 桌面」点击缩略图切换内置壁纸，勾选「启用动态壁纸」播放动画。按 `Super + Ctrl + W` 或点「选择壁纸」打开 Omarchy 选图器。开关默认开启，插电时播放动画。使用电池时默认在电量降至 30% 时切回静态壁纸，超过 30% 后恢复。下拉菜单可选择 10% 到 90% 的阈值，或在使用电池时始终使用动态或静态壁纸。关闭总开关后，所有供电状态都显示静态壁纸。

七张静态图由 Magpie 的 GPT Image 2 参考原图构图重绘。生成图为 1672 × 941 像素，离线用 Real-ESRGAN 重建细节，按原图的大范围明暗和色彩校准后输出 3840 × 2160 WebP。动态场景的首帧使用对应的新版静态图，随后以重绘图的材质、程序化几何和实时光照呈现运动。[浏览壁纸](../backgrounds/)

Bliss 和 Stonehenge 分层计算云的透光率和草地上的云影。Stonehenge 的草地由 5.2 万根分簇生长的草叶组成，风沿地面传播，草叶从固定的根部向叶尖弯曲。Home 的花茎、花头和叶片各有支点。Red Moon Desert 按沙脊高度和沙纹朝向计算扬尘和跳跃的沙粒。Follow 用鱼身截面构建曲面，胸鳍独立划水，折射光同时照亮鱼和水体。Autumn 的枝梢随风摆动，落叶在空中翻转，落地后逐渐停稳。Azul 的云和棕榈叶随风移动，海面、船体起伏、吃水线和倒影共用一组波浪。

开场过渡只在加载壁纸时播放一次。此后每张壁纸独立无限循环，Bliss 每轮 20 分钟，Stonehenge 18 分钟，Azul 15 分钟，其余四张各 8 分钟。云层在每轮内走完整圈，风、海浪和鱼鳍按整数次振动衔接，沙粒和落叶各自错开起落时间。

开发时，在仓库根目录运行 `bash tools/wallpaper/desktop`，可在当前 Omarchy 桌面直接使用工作区里的动态壁纸。它通过 Bubblewrap 从仓库加载 Luna 的壁纸组件，绘制在图标下方，跟随 `Super + Ctrl + W` 的选图和主题设置里的动态壁纸开关。按 `Ctrl + C` 或另开终端运行 `bash tools/wallpaper/desktop stop`，把背景交回当前安装的主题。

Luna 在桌面图层中用 Qt Quick 实时渲染当前场景，按场景以每秒 20 或 30 帧为目标，电池供电时降至 12、15 或 20 帧。锁屏、全屏、最大化及当前工作区有平铺窗口时暂停。切换到静态模式后释放场景资源。关闭系统动画、使用 Qt 软件渲染后端或选择其他图片时显示静态壁纸。

插件内附场景资源和编译好的着色器。开发时用装有 NumPy 和 OpenCV 的 Python 运行 `python3 tools/wallpaper/rebuild.py`，从 `backgrounds/` 重建场景资源和校验清单。可附加图片编号，例如 `python3 tools/wallpaper/rebuild.py 5 7`。修改 GLSL 后，用 Qt 6 Shader Tools 的 `qsb` 执行 `bash tools/wallpaper/bake` 重新编译。[查看生成代码](../tools/wallpaper/)

如需重新制作静态图，另备同名的重绘 PNG、参考 WebP 和含 `realesrgan-x4plus` 模型的 Real-ESRGAN ncnn Vulkan 工具。运行 `python3 tools/wallpaper/remaster.py 重绘图目录 参考图目录 realesrgan-ncnn-vulkan路径 输出目录`，确认构图后替换 `backgrounds/` 下的成品并重建对应场景。

## 开发与验证

在仓库根目录运行 `qml6 k1/Gallery.qml -- --zh-CN` 可单独审阅图标、控件、文字、间距和动效。在 [K1 组件库](../k1/README.md) 查看各端接入方法，修改后用 `./tools/k1 --check` 核对组件与应用。

在仓库根目录运行 `./tools/check`。除上述编译依赖外，需要 Bubblewrap、Qt 6 测试工具和本机 Omarchy。脚本在仓库内建立隔离环境，检查安装与恢复逻辑、Shell 插件、窗口管理和文件管理器。模块入口、状态流转及并行开发边界见 [架构说明](../ARCHITECTURE.md) 和 [开发约定](../AGENTS.md)。

## 许可与再分发

项目作者有权许可的原创代码、配置和文档采用 **MIT + NO CLAUDE License 1.0**（`LicenseRef-MITNC-1.0`）。该许可允许符合条件的使用者修改、分发和商业使用。分发副本或实质性部分时须保留版权、许可声明和第 2 条排除条款，衍生作品也须遵守该条款。[项目许可证](../LICENSE) · [上游模板](https://github.com/the-shop/mitnc)

MITNC 排除 Anthropic 及第 2 条定义的相关方，因此属于源码可用许可，未满足 OSI 开源定义第 5 条。[首页](../README.md) 的 NOTICE 表达本仓库对 Claude 访问的要求。许可证第 2(c) 条允许独立用户为自身与 Anthropic 无关的目的选择工具，具体授权范围以许可证全文为准。[OSI 开源定义](https://opensource.org/osd)

第三方代码、依赖、字体及美术素材各自适用原有条款。分发时须保留相关声明，单独发布预编译的 `luna-files` 还需满足 7-Zip 等库的源码与重新链接要求。[第三方代码与许可审查](../THIRD_PARTY.md)

## 来源

主题结构遵循 [Omarchy 制作主题手册](https://omarchy.org/manual/making-your-own-theme/)。以下记录列出素材来源、设计参考和制作方法。

- 七张壁纸的构图和色彩参考来自 [kyryl-bogach/omarchy-luna-xp-theme](https://github.com/kyryl-bogach/omarchy-luna-xp-theme/tree/96684c762ae4f9cc008de026d0017046151fd6db/backgrounds)。[摄影署名与原图来源](https://github.com/kyryl-bogach/omarchy-luna-xp-theme/blob/96684c762ae4f9cc008de026d0017046151fd6db/SOURCES.md)
- 桌面右键菜单参照 [Windows XP 教程第 19 页](https://computercca.com/wp-content/uploads/2025/02/windows.pdf#page=19) 和 [排列图标子菜单截图](https://www.freeemailtutorials.com/microsoftWindows/i/imgD.jpg)。
- 任务栏窗口菜单的图标、排列和键盘操作参照 [X vs. XP 第 89 页](https://danpouliot.com/wp-content/uploads/2018/11/XvsXP.pdf#page=89)。
- 任务栏资源监控的布局与交互参考 [TrafficMonitor](https://trafficmonitor.org/) 的[任务栏窗口设置](https://github.com/zhongyang219/TrafficMonitor/wiki/选项设置)。
- 资源管理器的总览、硬件详情和进程检查界面参考 [Pulse](https://pulse.egoist.dev/)。
- 默认鼠标指针和四向滚动指针由 TaglesMalsto 从 Windows XP 的 `user32.dll` 提取，本项目将其转换为 Xcursor 格式。[Original Classic Win2000/XP Cursors](https://www.rw-designer.com/cursor-set/classic-1)
- 系统与文件图标、罗技设置入口、网络设备和代理节点图形使用 [K1 珍珠母版](../k1/icons/pearl.js)。应用保留[文件名映射](../alextjy.luna/icons.json)，外部应用和用户指定的图标沿用各自资源。
- 压缩包管理器静态链接 7-Zip 26.06 的部分代码（GNU LGPL 2.1 或后续版本，部分文件采用 BSD 等许可）。RAR 解码器另受 unRAR 条款约束，禁止用它开发兼容 RAR 的压缩程序。随附的源码包包含 7-Zip 的 `DOC/License.txt`、`DOC/copying.txt`、libarchive 3.8.11、zlib、bzip2、XZ、LZ4 和 Zstandard 的库源码及各自许可。可用仓库中的 CMake 构建文件重新编译和链接。[7-Zip](https://www.7-zip.org/) · [源码包](../alextjy.luna/files/vendor/sources.tar.xz) · [上游版本和校验值](../alextjy.luna/files/vendor/bundle.py)
- 文件传输由 [K1 Widgets](../k1/qt/widgets.cpp) 绘制。Luna 控件位图的部分素材来自 [Windows UI Assets](https://github.com/bartekl1/windows-ui-assets/tree/21970f48b8f66b4d44742cb30388c1454512d681)。
- 系统音效取自 [BrycesPix 的 Windows XP 音效存档](https://lelegofrog.github.io/winwavxp.html)，按桌面事件命名，保留原始 WAV 数据。
- Luna 标准蓝的窗框与控件位图参考 [luna.msstyles](https://github.com/jewalky/lunatic/blob/2602b6c2e51e284a53a27ff21420ed5bc56012e5/luna.msstyles)。
- [24 张 Windows XP 原始账户图片](https://archive.org/details/WindowsXPUserAccountPictures) 从 48 × 48 BMP 无损转换为 PNG。
- 开始按钮和锁屏共用以 Omarchy 自带的 `icon.png` 为轮廓的四色图标，渐变和立体光影参考 [Windows XP Logo](https://commons.wikimedia.org/wiki/File:Windows_XP_Logo.svg)。
- 锁屏布局和配色参考 [Windows XP 欢迎屏幕截图（第 3 页）](https://people.stfx.ca/igondra/csci235/lectures/WinXP_new.pdf#page=3) 和 [ReactOS 的 NT5 登录界面](https://github.com/reactos/reactos/tree/master/base/system/logonui)。
- 早期菜单和托盘动效的参考片段来自 [XP 桌面录屏 1:57](https://www.youtube.com/watch?v=BildRNS7M84&t=117s)、[菜单操作 18:11](https://www.youtube.com/watch?v=BildRNS7M84&t=1091s) 和 [通知区演示 1:22](https://www.youtube.com/watch?v=c8cXYXOeW-0&t=82s)。
- 标题栏移动和菜单效果参考微软的 [DrawAnimatedRects](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-drawanimatedrects)、[AnimateWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-animatewindow) 和 [SystemParametersInfoW](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-systemparametersinfow)。
- 中文候选框沿用[智能 ABC 输入法教材截图（第 16 页）](https://www.ecsponline.com/yz/B73232A7A27294A2A82E6133D054B84F6000.pdf#page=16)中的竖排选词方式。配色、间距与图标由 K1 生成，皮肤配置依据 [Fcitx5 ClassicUI 的主题定义](https://github.com/fcitx/fcitx5/blob/master/src/ui/classic/theme.h)。
