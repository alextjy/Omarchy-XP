# 参与开发 · Contributing

[中文手册](docs/guide.md) · [English guide](docs/guide.en.md) · [开发约定 / Guidelines](AGENTS.md) · [架构 / Architecture](ARCHITECTURE.md)

## 提交问题

请在 [Issues](https://github.com/alextjy/Omarchy-XP/issues/new/choose) 选择故障或功能建议模板。故障报告请写明版本、安装方式、复现步骤和实际结果。可在「关于与诊断」复制检查结果，或运行 `omarchy-xp doctor`。删除个人信息后再附上相关部分。安全问题请走[私下报告流程](SECURITY.md)。

## 提交改动

1. 阅读开发约定和相关模块的状态表，检查工作树，保留其他人的改动和未跟踪文件。把一次改动集中在一个用户任务上。
2. 将构建、缓存、临时 HOME 和测试输出放在仓库内部，隔离桌面会话。使用[手册列出的依赖](docs/guide.md#系统与依赖)，另备 Bubblewrap、Qt 6 测试工具和本机 Omarchy。在仓库根目录运行 `./tools/check`。
3. 从实际操作入口验证修改。界面改动同步简中、繁中、英文，检查键盘、触控、小屏和缩放。安装改动覆盖首次安装、升级、失败恢复、切换主题和卸载，验证后来编辑的文件得以保留。
4. 同步受影响的手册、状态表及第三方来源。合并请求中给出复现或使用步骤、验证结果和未覆盖情况。界面改动可附去除个人信息的截图。

运行 `./tools/check-i18n` 可单独检查源码中的词条、动态键和占位符。`./tools/check-i18n --unused` 列出可能过期的词条，删除前请核对动态拼接、旧设置和不同版本的命令行提示。

## Report a problem

Choose a [bug or feature template](https://github.com/alextjy/Omarchy-XP/issues/new/choose). Include the version, installation method, steps and actual result. Copy relevant checks from **About and diagnostics** or run `omarchy-xp doctor`. Remove personal information before posting. [Report security issues privately](SECURITY.md).

## Submit a change

1. Read the project guidelines and the relevant architecture table. Check the working tree and preserve other contributors' changes, including untracked files. Focus the patch on one user task.
2. Keep builds, caches, temporary home directories and test output inside the repository. Isolate the desktop session. Install the [build dependencies](docs/guide.en.md#requirements), Bubblewrap and Qt 6 test tools on a machine with Omarchy. Run `./tools/check` from the repository root.
3. Verify the change through the user-facing entry point. For UI changes, check Simplified Chinese, Traditional Chinese and English, keyboard and touch input, small displays and scaling. For installer changes, check first install, upgrade, failed upgrade recovery, theme switching, removal and preservation of user edits.
4. Update affected guides, state tables and third-party credits. Include reproduction steps, results and gaps in your pull request. Redact personal information in screenshots.

Run `./tools/check-i18n` to check extracted translations, dynamic keys and placeholders. Review `./tools/check-i18n --unused` against computed keys, older settings and CLI versions before removing entries.
