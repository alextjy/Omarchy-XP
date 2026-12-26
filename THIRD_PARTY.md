# 第三方代码与许可审查

2026 年 12 月 20 日核对了当前工作树、项目开发记录、源码中的来源说明、构建和安装脚本、内附归档及上游许可。项目作者有权许可的原创代码、配置和文档采用 [MITNC-1.0](LICENSE)。第三方作品沿用各自的许可，项目的排除条款仅适用于作者有权施加这些条件的部分。下表列出有来源记录或可从构建和调用路径确认的复用。早期改动缺少逐文件提交历史，无法据此排除所有未标注片段。

## 随项目提供或在安装时复制的代码

| 来源 | 位置和用途 | 使用及分发条件 |
| --- | --- | --- |
| [lunar-javascript 1.7.9](https://github.com/6tail/lunar-javascript/tree/43ead756ff64110b870d1bc6cd49de852c88277b) | [LunarCalendar.js](alextjy.luna/LunarCalendar.js) 使用由上游年历生成的农历月份、闰月和新年偏移量 | © 2018 6tail，MIT。数据表所在文件附[许可全文](alextjy.luna/LunarCalendar.js#L72) |
| [cloudwu/abcm 0.1.0](https://github.com/cloudwu/abcm/tree/637055ac46269dccb7bfdcd45d8874b72b890c5c)（2026-11-13） | [智能 ABC·改](alextjy.luna/abcm/) 的 Rime 方案、Lua 脚本与笔画表。上游注明笔画表源自 [andelf/remi-znabc](https://github.com/andelf/remi-znabc)。Luna 使用独立方案名及索引，适配 Lua 5.5、会话状态和可配置的拼写、提示与关键词 | © 2026 codingnow.com。MIT 允许修改及分发，保留[原版权及许可](alextjy.luna/abcm/LICENSE)。Fcitx5、Rime 和朙月拼音词典由系统软件包提供 |
| [DiskTree](https://github.com/tobi/disktree/blob/main/LICENSE) | [treemap.cpp](alextjy.luna/files/src/treemap.cpp) 移植了 squarify 树图布局算法 | MIT 允许修改和分发，保留作者及许可。[署名](alextjy.luna/files/LICENSE) |
| [Omacut](https://github.com/omacom/omacut/blob/master/LICENSE)、[Monologue](https://github.com/omacom/monologue/blob/master/LICENSE) 等 Omarchy 应用模板 | 文件管理器的起始工程，具体模板版本未记录 | MIT 允许沿用和修改模板，保留[原声明](alextjy.luna/files/LICENSE) |
| [omarchy-hyprland-titlebars 0.7.4 和 hyprbars](https://github.com/omacom/omarchy-hyprland-titlebars#origin-and-license) | [窗口装饰和交互](alextjy.luna/frame/) | Omarchy 修改用 MIT，hyprbars 用 BSD-3-Clause。允许修改和分发，保留两份声明及免责条款，禁止擅用作者名义背书。[NOTICE](alextjy.luna/frame/NOTICE) |
| [Omarchy 4.6.1](https://github.com/omacom/omarchy/blob/v4.6.1/LICENSE) | [luna-lock](luna-lock) 复制本机锁屏插件，在 LockView 加入欢迎屏幕，在 Service 接入随行锁 | MIT 允许修改和分发。主题和锁屏副本附带 [Omarchy 许可](alextjy.luna/Omarchy.LICENSE) |
| [Cua Hyprland 插件 0.82.1](https://github.com/trycua/cua/releases/tag/cua-driver-rs-v0.82.1) | [自动恢复](luna_installer/cua_plugin.py) 在需要本地构建时下载经 SHA-256 校验的独立源码包，版本为 `9daf84643781286443a1fcb949c0e76abfa9bd75`，归档 SHA-256 为 `051961f80e3dd7213df7036b93adcd37eb795fda23fed9c152794c3ce9734008`，使用上游 CMake 输入选项 | MIT，版权归 Cua AI, Inc. 所有。缓存的原始归档包含 `LICENSE.md` 和 `SOURCE-PROVENANCE.json` |
| [wayland-protocols](https://gitlab.freedesktop.org/wayland/wayland-protocols) | [capture/build](alextjy.luna/capture/build) 从系统的三个 XML 生成窗口列表及捕获绑定 | 逐协议适用 MIT 或 X11 风格许可。允许生成和分发，保留版权及许可，遵守宣传限制。[1.50 版声明](alextjy.luna/capture/NOTICE) |
| [wlr-protocols](https://github.com/swaywm/wlr-protocols/blob/c11408942e2fb54d41dadb84cdf844331076ae11/unstable/wlr-virtual-pointer-unstable-v1.xml) | [虚拟指针协议](alextjy.luna/capture/wlr-virtual-pointer-unstable-v1.xml) 由 `wayland-scanner` 生成客户端绑定，供手机远程桌面使用 | © 2019 Josef Gajdusek，MIT。协议文件保留原版权和许可全文 |
| [CablePeek](https://github.com/diegobruegger-prog/cablepeek/blob/main/LICENSE) | [cablepeek.py](alextjy.luna/cablepeek.py) 和 CablePeek.qml 在 Linux 上实现线材检测与提示。可确认功能参考，未定位到直接移入的 Swift 源文件 | MIT 允许复用，已保留[上游许可](alextjy.luna/CablePeek.LICENSE) |

## 静态链接的压缩库

安装时由 [CMake](alextjy.luna/files/vendor/CMakeLists.txt) 从[内附源码包](alextjy.luna/files/vendor/sources.tar.xz)构建。版本、下载地址和原始发行包摘要见 [bundle.py](alextjy.luna/files/vendor/bundle.py)。表中路径均相对于该归档。裁剪后的包还包含构建脚本和未参与链接的工具源码，再发布源码包时须保留各文件中的许可。

| 组件 | 许可与允许范围 | 归档中的依据 |
| --- | --- | --- |
| 7-Zip 26.06 | 主要为 LGPL-2.1-or-later，允许按条件静态链接。LZFSE、ZstdDec 和 Xxh64 等适用 BSD-3-Clause、BSD-2-Clause 或文件内声明。RAR 解码部分另受 unRAR 限制，只用于读取和解压，禁止用于开发兼容 RAR 的压缩程序 | `7zip/DOC/License.txt`、`7zip/DOC/copying.txt`、`7zip/DOC/unRarLicense.txt` |
| libarchive 3.8.11 | 以 BSD-2-Clause 为主，部分代码另有 BSD-3-Clause、公共领域或多许可选择。允许分发，保留各文件要求的声明和免责条款 | `libarchive/COPYING` 和各文件头 |
| zlib 1.4、bzip2 1.0.8 | 分别适用 Zlib 和 bzip2 许可。允许修改和分发，注明改动、保留声明、如实说明来源 | `zlib/LICENSE`、`bzip2/LICENSE` |
| XZ Utils 5.8.5 | 链接的 liblzma 为 0BSD。包内另含有 GPL 和 LGPL 条款的工具与辅助文件 | `xz/COPYING`、`xz/COPYING.*` |
| LZ4 1.11.1、Zstandard 1.6.0 | 库分别用 BSD-2-Clause、BSD-3-Clause（Zstandard 亦提供 GPLv2 选项）。允许修改和分发，保留声明及免责条款 | `lz4/lib/LICENSE`、`zstd/LICENSE`、`zstd/COPYING` |

**发布预编译的 luna-files 时**，须显著说明使用 7-Zip，附许可及相关版权声明，允许用户修改库和为调试修改而逆向工程。按 LGPL 2.1 第 6 条，可随包提供对应库源码、应用源码或可重链接的目标文件和构建材料，使用户能够替换库并重新链接。当前仓库提供 [应用源码和构建文件](alextjy.luna/files/)及内附库源码。单发可执行文件会缺失这些材料。[LGPL 2.1 第 6 条](https://spdx.org/licenses/LGPL-2.1-or-later.html)

## 系统库、外部程序与服务

- 图床上传连接本机 [HTTP 服务](https://piclist.cn/en/core/cli) 或按需调用 [PicList-Core](https://github.com/Kuingsmile/PicList-Core)（MIT）。[安装器](luna_installer/components.py) 校验 npm 包 `piclist@3.2.0` 的 SHA-512，使用 npm 和 Node.js 24.15 以上的 24.x 或 26 以上版本安装到独立用户目录。[上传适配器](alextjy.luna/files/src/upload.mjs) 每批创建一个客户端。若另行分发该引擎，须保留其版权和许可，逐项检查依赖的许可。
- [体积压缩和格式转换](alextjy.luna/files/src/conversion.cpp) 复用 Qt 和内置归档引擎，其他格式调用系统程序。验证版本为 [ImageMagick 7.1.2-38](https://imagemagick.org/license/)（ImageMagick License）、[libheif 1.23.7](https://github.com/strukturag/libheif)（LGPLv3）、[FFmpeg 9.1](https://github.com/FFmpeg/FFmpeg/blob/master/LICENSE.md)（LGPL 2.1+，启用 libx264 等组件时适用 GPL）、[Ghostscript 10.08.1](https://github.com/ArtifexSoftware/ghostpdl/blob/master/README)（AGPLv3 或商业许可）和 [LibreOffice 26.8.3](https://www.libreoffice.org/licenses/)（MPL 2.0 及其第三方组件许可）。这些程序由用户按需安装，主题包仅提供调用代码。
- [双 MCP 配置](luna_installer/computer_use.py) 使用本机独立安装的 [Cua Driver 0.82.1](https://github.com/trycua/cua/releases/tag/cua-driver-rs-v0.82.1) 和 [computer-use-linux 0.7.73](https://github.com/agent-sh/computer-use-linux/releases/tag/v0.7.73)（MIT）。Cua Live 使用同一驱动的原生分组工具。Qt 后台按键使用 Cua 的[应用名单](https://github.com/trycua/cua/blob/cua-driver-rs-v0.82.1/libs/cua-driver/rust/crates/platform-linux/src/wayland/hyprland_compatibility.rs)。可选终端调用 Ghostty 与 tmux，临时访客浏览器使用本机 Chromium 系浏览器。上述程序由各自的软件包提供。
- [随行锁](alextjy.luna/lock/proximity/) 链接系统 Qt 6 D-Bus 和 OpenSSL，通过 D-Bus 访问 BlueZ 和 systemd-logind。[手机端](android/) 使用 Android 平台的 BluetoothGatt、前台服务和 Android Keystore。两端通信协议由本项目实现。
- [OpenLogi 0.9.0](https://github.com/AprilNEA/OpenLogi/blob/v0.9.0/Cargo.toml) 由 AprilNEA 提供。[罗技设备页](alextjy.luna/OpenLogiDesktop.qml) 通过[内嵌视图](alextjy.luna/capture/logitech.cpp)运行本机 `openlogi-desktop`，通过 [openlogi.py](alextjy.luna/openlogi.py) 调用 `openlogi api` 和用户服务。设备图片和按键位置由[上游客户端](https://github.com/AprilNEA/OpenLogi/blob/v0.9.0/crates/openlogi-desktop/src/services/assets/sync.rs)按需获取和缓存。客户端、Rust 源码和设备资源均由 OpenLogi 独立提供。上游代码可选 [MIT](https://github.com/AprilNEA/OpenLogi/blob/v0.9.0/LICENSE-MIT) 或 [Apache-2.0](https://github.com/AprilNEA/OpenLogi/blob/v0.9.0/LICENSE-APACHE)。若分发其代码，MIT 要求保留版权及许可，Apache-2.0 还要求标明改动并按适用情况保留 NOTICE。品牌、图标另有[使用限制](https://github.com/AprilNEA/OpenLogi#license)。
- 内嵌视图链接系统 [libxcb](https://gitlab.freedesktop.org/xorg/lib/libxcb)（X11 许可），调用独立的 [Xvfb](https://www.x.org/releases/current/doc/man/man1/Xvfb.1.xhtml) 进程。两者均由系统包提供。
- [文件管理器](alextjy.luna/files/CMakeLists.txt)、[窗口装饰](alextjy.luna/frame/build)及预览组件使用系统库。Qt 6（含 [Qt PDF](https://doc.qt.io/qt-6/qtpdf-index.html)）和 Quickshell 有 LGPLv3 路径，GLib/GIO、libudev 有 LGPL 2.1+ 路径。发布链接后的程序时保留适用许可、声明和用户替换兼容库的能力。OpenSSL 使用 Apache-2.0，Hyprland、hyprgraphics 使用 BSD-3-Clause，llhttp、libtsm、libei、libdrm、libinput、Pixman、Wayland、xkbcommon、Lua 主要使用 MIT 类条款。打包系统库时按实际版本逐文件核对。
- [LocalSend 协议 2.2](https://github.com/localsend/protocol) 由 [C++ 收发模块](alextjy.luna/files/src/localsend.cpp)实现。设备收藏兼容性参考官方 [v1.17.0 查询路径](https://github.com/localsend/localsend/blob/v1.17.0/common/lib/src/task/discovery/http_target_discovery.dart)与 [v1.19.1 客户端](https://github.com/localsend/localsend/tree/v1.19.1)（[Apache-2.0](https://github.com/localsend/localsend/blob/v1.19.1/LICENSE)）。面板和浏览器页面在本仓库实现。二维码可选调用独立的系统命令 [qrencode](https://github.com/fukuchi/libqrencode)（LGPL-2.1+）。
- [age 1.4.0](https://github.com/FiloSottile/age/tree/v1.4.0) 的 `age`、`age-keygen` 和 `age-inspect` 由系统软件包提供，通过命令行、终端和标准输入输出独立调用。上游采用 [BSD-3-Clause](https://github.com/FiloSottile/age/blob/v1.4.0/LICENSE)。
- Cryptomator 使用两个独立程序。[CLI 0.7.0](https://github.com/cryptomator/cli/releases/tag/0.7.0) 负责新建和挂载保险库，采用 [AGPLv3](https://github.com/cryptomator/cli/blob/0.7.0/LICENSE.txt)。[桌面版 1.20.0](https://github.com/cryptomator/cryptomator/releases/tag/1.20.0) 负责高级管理，采用 [GPL-3.0-or-later](https://github.com/cryptomator/cryptomator/blob/1.20.0/pom.xml)。[按需安装器](luna_installer/cryptomator.py) 从上游下载，核对版本和 SHA-256 后在用户目录安装。XP 的发布包仅包含自行编写的操作界面和调用代码，第三方程序及其依赖沿用各自的许可。
- [VeraCrypt 1.26.31](https://github.com/veracrypt/VeraCrypt/tree/VeraCrypt_1.26.31) 通过系统安装的独立程序调用。文件管理器使用 Linux 命令行和官方图形界面，入口图标使用 K1 的保险库图形。上游采用 Apache License 2.0 和 TrueCrypt License 3.0，详见[许可原文](https://github.com/veracrypt/VeraCrypt/blob/VeraCrypt_1.26.31/License.txt)。
- [ClamAV](https://github.com/Cisco-Talos/clamav/blob/clamav-1.5.5/COPYING.txt)（GPLv2）、[Mihomo](https://github.com/MetaCubeX/mihomo/blob/Meta/LICENSE)（GPLv3）、[Mole](https://github.com/tw93/Mole/blob/9be77d00a92b64b6aa88a9a92f6e5584bbeb064c/LICENSE)（GPLv3）、[Syncthing](https://github.com/syncthing/syncthing/blob/main/LICENSE)（MPL-2.0）和 [Tailscale 客户端](https://github.com/tailscale/tailscale/blob/v1.104.7/LICENSE)（BSD-3-Clause）通过命令、独立服务或接口调用。[可选组件安装器](luna_installer/components.py) 调用系统包管理器或下载独立安装脚本。当前调用方式允许这些程序单独运行。若改为捆绑分发，GPL 程序需满足对应源码提供义务，MPL 涉及受覆盖文件的源码，BSD 需保留声明。Tailscale 本机包元数据写 MIT，核对上游标签及包内 LICENSE 均为 BSD-3-Clause。
- [VirusTotal](alextjy.luna/files/src/virustotal.cpp) 使用网络服务。公共 API 禁止用于商业产品、商业服务以及不贡献新文件的业务流程，并有限额。商业集成需单独核对服务授权。[官方条款](https://docs.virustotal.com/reference/public-vs-premium-api)

## 设计参考与资源授权

手机远程桌面的交互参考 [TailRemote 的产品说明](https://github.com/LewisOrton/tailremote)。连接协议、Android 界面、窗口与应用操作、画面传输和输入实现由本项目独立开发。桌面端调用系统的 Tailscale CLI 和 `wtype`。手机首页沿用项目的 Omarchy 标识。

[TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor/blob/master/LICENSE) 的许可含 Anti-996 条件，包含原文展示及劳动用工要求。项目记录显示资源监控参考其布局，资源管理器参考 [Pulse](https://pulse.egoist.dev/)，未发现直接引入两者源码的证据。Pulse 官网链接的开源仓库是其开发框架 MyGo，尚未查到 Pulse 应用源码的复用许可。

[K1 组件库](k1/README.md) 内附 Inter、JetBrains Mono、Noto Serif，来自 Google Fonts 的 `ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9` 版本。三款字体各自遵循 SIL Open Font License 1.1，原始文件名、版权与许可随字体提供。其他地区、符号与兼容字体由系统提供。[来源与许可](k1/NOTICE.md) · [匹配顺序](k1/fonts/families.json)

K1 的[珍珠图标母版](k1/icons/pearl.js)与生成器、文件传输和窗口过渡由本项目绘制与实现。独立库保留既有 Luna 窗框和控件位图，素材来源见 [K1 声明](k1/NOTICE.md)。

**仍待确认的再分发权**包括既有 XP 指针、头像、控件位图、音效及壁纸等素材。现有记录列出提取、转换或参考来源，未提供覆盖全部素材的再分发授权。微软限制将产品图标用于软件，并禁止单独分发其 WAV 等文件。来自其他仓库的副本仍需核对原权利人的授权。公开分发涉及这些素材的版本前，需取得适用许可或换用授权清晰的资源。[微软版权内容使用规则](https://www.microsoft.com/en-us/legal/intellectualproperty/copyright/permissions)
