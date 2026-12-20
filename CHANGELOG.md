# 版本记录 · Changelog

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
