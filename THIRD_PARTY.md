# 第三方代码与许可审查

2026 年 12 月 20 日核对了当前工作树、项目开发记录、源码中的来源说明、构建和安装脚本、内附归档及上游许可。项目作者有权许可的原创代码、配置和文档采用 [MITNC-1.0](LICENSE)。第三方作品沿用各自的许可，项目的排除条款仅适用于作者有权施加这些条件的部分。下表列出有来源记录或可从构建和调用路径确认的复用。早期改动缺少逐文件提交历史，无法据此排除所有未标注片段。

## 随项目提供或在安装时复制的代码

| 来源 | 位置和用途 | 使用及分发条件 |
| --- | --- | --- |
| [lunar-javascript 1.7.9](https://github.com/6tail/lunar-javascript/tree/43ead756ff64110b870d1bc6cd49de852c88277b) | [LunarCalendar.js](alextjy.luna/LunarCalendar.js) 使用由上游年历生成的农历月份、闰月和新年偏移量 | © 2018 6tail，MIT。数据表所在文件附[许可全文](alextjy.luna/LunarCalendar.js#L72) |
| [DiskTree](https://github.com/tobi/disktree/blob/main/LICENSE) | [treemap.cpp](alextjy.luna/files/src/treemap.cpp) 移植了 squarify 树图布局算法 | MIT 允许修改和分发，保留作者及许可。[署名](alextjy.luna/files/LICENSE) |
| [Omacut](https://github.com/omacom/omacut/blob/master/LICENSE)、[Monologue](https://github.com/omacom/monologue/blob/master/LICENSE) 等 Omarchy 应用模板 | 文件管理器的起始工程，具体模板版本未记录 | MIT 允许沿用和修改模板，保留[原声明](alextjy.luna/files/LICENSE) |
| [omarchy-hyprland-titlebars 0.7.4 和 hyprbars](https://github.com/omacom/omarchy-hyprland-titlebars#origin-and-license) | [窗口装饰和交互](alextjy.luna/frame/) | Omarchy 修改用 MIT，hyprbars 用 BSD-3-Clause。允许修改和分发，保留两份声明及免责条款，禁止擅用作者名义背书。[NOTICE](alextjy.luna/frame/NOTICE) |
| [Omarchy 4.6.1](https://github.com/omacom/omarchy/blob/v4.6.1/LICENSE) | [luna-lock](luna-lock) 复制本机锁屏插件并调整 LockView。[开机钩子](alextjy.luna/boot/omarchy-xp) 在启动镜像内保留原生 Splash | MIT 允许修改和分发。主题和锁屏副本附带 [Omarchy 许可](alextjy.luna/Omarchy.LICENSE)。分发定制启动镜像时也要附原声明 |
| [wayland-protocols](https://gitlab.freedesktop.org/wayland/wayland-protocols) | [capture/build](alextjy.luna/capture/build) 从系统的三个 XML 生成窗口列表及捕获绑定 | 逐协议适用 MIT 或 X11 风格许可。允许生成和分发，保留版权及许可，遵守宣传限制。[1.50 版声明](alextjy.luna/capture/NOTICE) |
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

- [OpenLogi 0.9.0](https://github.com/AprilNEA/OpenLogi/blob/v0.9.0/Cargo.toml) 由 AprilNEA 提供。[罗技页面](alextjy.luna/OpenLogi.qml) 经 [openlogi.py](alextjy.luna/openlogi.py) 调用独立的 `openlogi api` 进程及用户服务。当前主题包不含其 Rust 源码或可执行文件。上游代码可选 [MIT](https://github.com/AprilNEA/OpenLogi/blob/v0.9.0/LICENSE-MIT) 或 [Apache-2.0](https://github.com/AprilNEA/OpenLogi/blob/v0.9.0/LICENSE-APACHE)。若分发其代码，MIT 要求保留版权及许可，Apache-2.0 还要求标明改动并按适用情况保留 NOTICE。品牌、图标另有[使用限制](https://github.com/AprilNEA/OpenLogi#license)。
- [文件管理器](alextjy.luna/files/CMakeLists.txt)、[窗口装饰](alextjy.luna/frame/build)及预览组件使用系统库。Qt 6（含 [Qt PDF](https://doc.qt.io/qt-6/qtpdf-index.html)）和 Quickshell 有 LGPLv3 路径，GLib/GIO、libudev 有 LGPL 2.1+ 路径。发布链接后的程序时保留适用许可、声明和用户替换兼容库的能力。OpenSSL 使用 Apache-2.0，Hyprland、hyprgraphics 使用 BSD-3-Clause，llhttp、libtsm、libei、libdrm、libinput、Pixman、Wayland、xkbcommon、Lua 主要使用 MIT 类条款。打包系统库时按实际版本逐文件核对。
- [LocalSend 协议 2.2](https://github.com/localsend/protocol) 由 [C++ 收发模块](alextjy.luna/files/src/localsend.cpp)实现。未发现打包官方客户端代码。复用[官方客户端](https://github.com/localsend/localsend/blob/main/LICENSE)源码时须遵守 Apache-2.0。
- [age 1.4.0](https://github.com/FiloSottile/age/tree/v1.4.0) 的 `age`、`age-keygen` 和 `age-inspect` 由系统软件包提供，通过命令行、终端和标准输入输出独立调用。上游采用 [BSD-3-Clause](https://github.com/FiloSottile/age/blob/v1.4.0/LICENSE)。
- Cryptomator 使用两个独立程序。[CLI 0.7.0](https://github.com/cryptomator/cli/releases/tag/0.7.0) 负责新建和挂载保险库，采用 [AGPLv3](https://github.com/cryptomator/cli/blob/0.7.0/LICENSE.txt)。[桌面版 1.20.0](https://github.com/cryptomator/cryptomator/releases/tag/1.20.0) 负责高级管理，采用 [GPL-3.0-or-later](https://github.com/cryptomator/cryptomator/blob/1.20.0/pom.xml)。[按需安装器](luna_installer/cryptomator.py) 从上游下载，核对版本和 SHA-256 后在用户目录安装。XP 的发布包仅包含自行编写的操作界面和调用代码，第三方程序及其依赖沿用各自的许可。
- [VeraCrypt 1.26.31](https://github.com/veracrypt/VeraCrypt/tree/VeraCrypt_1.26.31) 通过系统安装的独立程序调用。文件管理器使用 Linux 命令行和官方图形界面，图标从系统图标主题读取。上游采用 Apache License 2.0 和 TrueCrypt License 3.0，详见[许可原文](https://github.com/veracrypt/VeraCrypt/blob/VeraCrypt_1.26.31/License.txt)。
- [ClamAV](https://github.com/Cisco-Talos/clamav/blob/clamav-1.5.5/COPYING.txt)（GPLv2）、[Mihomo](https://github.com/MetaCubeX/mihomo/blob/Meta/LICENSE)（GPLv3）、[Mole](https://github.com/tw93/Mole/blob/9be77d00a92b64b6aa88a9a92f6e5584bbeb064c/LICENSE)（GPLv3）、[Syncthing](https://github.com/syncthing/syncthing/blob/main/LICENSE)（MPL-2.0）和 [Tailscale 客户端](https://github.com/tailscale/tailscale/blob/v1.104.7/LICENSE)（BSD-3-Clause）通过命令、独立服务或接口调用。[可选组件安装器](luna_installer/components.py) 调用系统包管理器或下载独立安装脚本。当前调用方式允许这些程序单独运行。若改为捆绑分发，GPL 程序需满足对应源码提供义务，MPL 涉及受覆盖文件的源码，BSD 需保留声明。Tailscale 本机包元数据写 MIT，核对上游标签及包内 LICENSE 均为 BSD-3-Clause。
- [VirusTotal](alextjy.luna/files/src/virustotal.cpp) 使用网络服务。公共 API 禁止用于商业产品、商业服务以及不贡献新文件的业务流程，并有限额。商业集成需单独核对服务授权。[官方条款](https://docs.virustotal.com/reference/public-vs-premium-api)

## 设计参考与资源授权

[TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor/blob/master/LICENSE) 的许可含 Anti-996 条件，包含原文展示及劳动用工要求。项目记录显示资源监控参考其布局，资源查看器参考 [Pulse](https://pulse.egoist.dev/)，未发现直接引入两者源码的证据。Pulse 官网链接的开源仓库是其开发框架 MyGo，尚未查到 Pulse 应用源码的复用许可。

界面字体由系统提供。主题只包含[字体族匹配顺序](alextjy.luna/fonts/families.json)。微软雅黑、微软正黑体、苹方及 SF Pro 等商业字体的使用和再分发须取得相应授权。

**仍待确认的再分发权**包括 XP 图标、指针、头像、位图、动画、音效及壁纸等素材。现有记录列出提取、转换或参考来源，未提供覆盖全部素材的再分发授权。微软限制将产品图标用于软件，并禁止单独分发其 WAV 等文件。来自其他仓库的副本仍需核对原权利人的授权。公开分发涉及这些素材的版本前，需取得适用许可或换用授权清晰的资源。[微软版权内容使用规则](https://www.microsoft.com/en-us/legal/intellectualproperty/copyright/permissions)
