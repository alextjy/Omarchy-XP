# 版本记录 · Changelog

## v1.7.0-rc.1

### 中文

- 主题设置可立即检测 GitHub 更新、选择定时间隔和自动安装。运行 `omarchy-xp update --check` 也能检查当前可用版本。
- 单击任务栏读数打开资源查看器。悬停预览分区显示处理器、内存、显卡、网络和磁盘数据，总览和进程排行以颜色标出高占用。
- 「我的电脑」支持多个文件窗格、跨窗格拖放、远程位置及使用桌面门户的应用选取文件。Syncthing 使用本机服务的官方界面。
- 加入触发角、触摸板调节、最大化按钮分屏、农历与节假日订阅，扩展线缆识别、Omarchy 设置和插件管理。
- 添加触控规则时可预览键盘、鼠标和触摸板操作。标题栏和任务栏的每项手势旁都有可重播的指法演示。
- 更新字体和多语言界面。发行包与 `SHA256SUMS` 配套使用，安装说明见项目首页。

### English

- Check for GitHub releases in Theme Settings or with `omarchy-xp update --check`. Scheduled checks and automatic installation are opt-in.
- Click the taskbar readings to inspect resource usage. Preview panels and process lists highlight heavy use.
- Browse multiple folders, drag between panes, connect to remote storage and use Luna's file picker in portal-aware apps. Syncthing opens its official interface.
- Configure hot corners, touchpad gestures, snap layouts, lunar dates, holiday subscriptions, Omarchy and plugins. Cable detection covers more devices.
- Preview keyboard, mouse and touchpad triggers while editing a rule. Replay each gesture beside its title bar or taskbar action.
- Updated typography and translated interfaces. Use the archive with its matching `SHA256SUMS`.

## v1.6.0-rc.2

- 一键安装与更新通过 GitHub 发布页选择版本，解决共享网络中匿名 API 配额耗尽时的下载错误。RC1 用户可运行 `omarchy-xp update --version 1.6.0-rc.2`。
- Install and update now follow GitHub’s public release redirect to avoid anonymous API rate limits. On RC1, run `omarchy-xp update --version 1.6.0-rc.2`.

## v1.6.0-rc.1

候选版 · Release candidate

### 中文

- 安装脚本校验发行源码包的 SHA-256，并在缺少依赖时给出 pacman 命令。也可从本地源码离线安装，或选择仅安装桌面。
- 安装后可用 `omarchy-xp` 诊断、更新、回滚和卸载。「关于与诊断」显示版本和只读检查结果。
- 升级沿用首次安装备份。卸载时核对已管理的文件，保留用户后续修改。
- [使用手册](docs/guide.md) 收录窗口与触控操作、资源监控、我的电脑和网络工具的详细说明。

### English

- The installer checks the release archive against its SHA-256 checksum and suggests a pacman command for missing dependencies. Offline source builds and desktop-only installs are available.
- The installed `omarchy-xp` command provides diagnostics, updates, rollback and removal. **About and diagnostics** shows the version and read-only checks.
- Upgrades preserve the original installation backup. Removal checks managed files and keeps later user edits.
- The [user guide](docs/guide.en.md) covers windows and gestures, resource monitoring, My Computer and network tools.

[GitHub Releases](https://github.com/alextjy/Omarchy-XP/releases) · `omarchy-xp-1.6.0-rc.1.tar.gz` · `SHA256SUMS`
