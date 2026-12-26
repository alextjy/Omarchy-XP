# K1 柔光

K1 把蓝色立体窗框、珍珠白图标、现代分栏和等比动效做成一套可独立使用的界面组件。可以直接复制这个目录。组件接收数据和状态，向调用方发出操作意图。应用负责存储、权限、语言、窗口管理和操作结果。

[设计规范](DESIGN.md) · [组件手册源码](Gallery.qml) · [设计变量](tokens.json) · [资源与许可](NOTICE.md)

## 运行手册

在本目录使用 Qt 6 的 QML 运行器。需要 Qt Quick、Controls、Templates、Qt SVG 和可用的图形会话。使用 Qt 默认的可定制样式。手册跟随系统语言，也可在 `--` 后传 `--zh-CN`、`--zh-TW` 或 `--en`。

```sh
qml6 Gallery.qml -- --zh-CN
```

在图标页搜索、用方向键选择、按回车预览或复制名称。在控件页切换排序、显示名称与紧凑排列，拖动滑块检查 16–80 px 的细节。文字页可试排自己的内容。间距页展示主阶。动效页可拖动窗口、最小化到任务按钮、还原、反向关闭、打开边缘面板和切换减少动效。

## Qt Quick

将 `k1/` 放在使用方的 QML 文件旁。用带前缀的目录导入区分组件与 Qt 自带类型。下面的页面按回车或点右下角按钮打开选中图标的预览。

```qml
import QtQuick
import "k1/qml" as Kit
import "k1/qml/Tokens.js" as K1

Window {
    width: 800
    height: 560
    visible: true

    Kit.Rail {
        id: rail
        height: parent.height
        Kit.NavigationItem {
            width: parent.width
            selected: true
            text: qsTr("Icons")
            artwork: Kit.Icons.source("palette", 20)
            onClicked: grid.forceActiveFocus()
        }
    }
    Kit.Page { id: page; navigation: rail }
    Kit.IconGrid {
        id: grid
        anchors { top: page.top; left: page.left; right: page.right; bottom: actions.top }
        inset: page.inset
        onPreview: (name, bounds) => {
            preview.sourceBounds = bounds
            preview.opened = true
        }
    }
    Kit.ActionBar {
        id: actions
        page: page
        height: Math.max(implicitHeight, buttons.height + 2 * gap)
        Kit.ActionRow {
            id: buttons
            anchors { right: parent.right; rightMargin: actions.margin; verticalCenter: parent.verticalCenter }
            availableWidth: actions.available
            Kit.ActionButton {
                text: qsTr("Preview")
                enabled: !!grid.currentName
                onClicked: grid.previewCurrent()
            }
        }
    }
    Kit.WindowZoom {
        id: preview
        anchors.centerIn: parent
        opened: false
        sourceComponent: Kit.DialogFrame {
            width: 320
            height: 240
            workHeight: 520
            text: grid.currentName
            closeLabel: qsTr("Close")
            onDismiss: preview.opened = false
            Kit.Icon { anchors.centerIn: parent; name: grid.currentName; size: K1.thumb }
        }
    }
}
```

| 任务 | 组件和契约 |
| --- | --- |
| 定位与布局 | 同一父项下放置 `Rail`、`Page`、`PageHeader`、`ActionBar`。后两者通过 `page` 对齐内容区。折叠时让 `Page.overlay` 为真。`ActionRow` 按可用宽度排列实际可见的 `ActionButton`。放不下一行时自动等宽纵排。 |
| 选区与分组 | `NavigationItem` 暴露选中态与可访问名称。`Heading`、`Section`、`FormRow` 组织标题、分组和自适应表单。字段绑定 `fieldX`、`fieldY`、`fieldWidth`。 |
| 面板与菜单 | `MenuColumn` 逐行停靠，`MenuEntry` 暴露图标的实际来源 `origin`。`PaneStrip` 将可用宽度按边界取整均分，配合 `PaneCell` 保留每栏内容与焦点状态。紧凑模式用 `picked(key)` 切换当前栏。 |
| 录入与操作 | `Field`、`SearchField`、`Editor`、`Dropdown`、水平 `Slider`、`Check`、`CheckRow`、`ActionButton`、`ToolAction`。复选项绑定已接受值，处理 `picked(next)` 后更新状态。 |
| 无障碍与滚动 | `FocusRing`、`Tip`、`ScrollBar`。为纯图标按钮提供文本，为输入提供可访问名称。长值截断时保留全文。 |
| 接入宿主原生控件 | 复用 `ButtonFace`、`CheckMark`、`DropArrow`、`SliderFace` 和 `Selection`。让原有控件继续处理键盘、触控、焦点和无障碍。 |
| 图形与运动 | `Icons`、`Icon`、`IconGrid`、`DesktopTile`、`WindowFrame`、`DialogFrame`、`WindowZoom`、`EdgeSlide`、`Motion`。真实触发矩形用父项坐标，返回期间保留来源。 |

默认 `Kit.Theme` 提供字体、缩放和减少动效。自定义 `metrics` 时提供 `font`、`space(n)`、`duration(ms)` 和 `reduceMotion`，整个子树使用同一尺度。字号与间距都用逻辑像素，交给 Qt 做设备像素换算。

## Qt Widgets 与合成器

在 CMake 工程中加入目录并链接静态目标。需要 CMake 3.21 或更高、Qt 6.8 或更高及 C++17。

```cmake
add_subdirectory(k1/qt)
target_link_libraries(myapp PRIVATE K1::Widgets)
```

创建 `QApplication` 后调用 `K1::install()`。字体、位图、调色板、标准消息图标和原生控件状态随目标链接。[窗口示例与交互测试](tests/widgets.cpp)

- 工具窗口用 `K1::toolLayout`。用 `K1::pages()` 创建响应式分栏，`K1::band` 和 `K1::footer` 接收同一个导航对象。
- 自有侧栏用 `railArea`、`railLayout`、`railGroup` 和 `railButton`。分组可传初始展开状态和展开回调。长操作名称按词换行。使用 `RailRole::Destination` 的项目在导航成功后调用 `setChecked(true)`。需要附加计数等自有内容时用 `railLink` 配置已有按钮。
- 小型对话框用 `auto *body = K1::dialogLayout(&dialog)`，再用 `auto *fields = K1::form(body)` 和 `fields->addRow(...)` 添加字段。普通选项用 `K1::controlGroup(body)` 纵向排列。操作组用 `body->addWidget(buttons)`，让按钮与表单之间留出完整的组间距。
- 用 `K1::rows` 统一列表行，`K1::ValueLabel` 留存完整文本，`K1::Transfer` 展示有起点和终点的传输。
- 主操作旁有备选命令时使用 `QToolButton::MenuButtonPopup`。带文字时设为 `Qt::ToolButtonTextBesideIcon`，K1 在标签后保留 8 px 间距和独立的菜单区。仅有图标的导航按钮自动使用紧凑箭头。

合成器可单独包含 [zoom.hpp](qt/zoom.hpp)。这一层依赖 hyprutils。向 `K1::Zoom::Path` 提供类型、窗口、来源和可选的中断帧，传入同一坐标系的有效矩形。用 `sample(elapsedMs)` 计算当前矩形，`project` 处理帧缓冲边距。宿主处理帧回调、取消和资源释放。

## Android

使用 JDK 17 或更高版本，将主题、字体和可拉伸控件编入应用。示例使用 Android SDK 35、最低 API 31。

```sh
bash android/stage build/phone
```

脚本会创建构建目录。将 `build/phone/res` 作为资源目录，`build/phone/assets` 作为资产目录，把 `android/src/design/k1/*.java` 加入源文件。应用使用 `@style/K1Theme`。

调用方用 `K1Views.launch(this, button, intent)` 记录按钮在屏幕上可见的部分。目标页调用 `K1Views.page(this, R.layout.detail, R.id.root, K1Views.Motion.WINDOW)`。根视图整体运动，承接系统栏、刘海和键盘边距。顶边面板用 `Motion.TOP`，入口页用 `Motion.NONE`。返回按钮调用 `finishAfterTransition()`，中途返回从当前帧收回。无有效来源的页面、确认框以及关闭系统动画时的页面直接显示。

使用 `icon`、`emptyIcon`、`select`、`reveal`、`dialog` 处理运行时创建的控件。较多入口使用 `K1Views.stackedTab` 和 `K1StackedTab` 上图下字，保留横向滚动来容纳长译文和大字号。布局使用 dp，文字使用 sp。

## 修改与检查

1. 在 [tokens.json](tokens.json) 增加语义角色，在 [fonts/families.json](fonts/families.json) 维护地区字体顺序。用 `python3 -B build.py` 生成 QML、C++、Lua、Java、XML、Fontconfig 和 QML 类型目录。生成文件要随源码提交。
2. 在 [pearl.js](icons/pearl.js) 维护图标。下列命令需要 Node.js，PNG 另需 `rsvg-convert`。省略名称可导出全部图标。修改消息图标后同步刷新 Widgets 资源。
3. 修改控件时同步手册和回归用例。独立测试只读本目录的组件源码，构建输出写入 `build/`。

```sh
node icons/render.cjs build/svg svg 64
node icons/render.cjs build/png png 16 folder network
node icons/render.cjs icons/standard png 96 info warning remove help
python3 -B build.py --check
python3 -B lint.py
python3 -B tests/test_lint.py
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software qmltestrunner -input tests
cmake -S qt -B build/qt -DBUILD_TESTING=ON
cmake --build build/qt
ctest --test-dir build/qt --output-on-failure
```

### 在其他工程中执行设计检查

把组件库放到新项目的 `k1/` 目录。在新项目根目录运行以下命令，将 `src` 换成自有界面目录。可以一次传入多个目录。

```sh
python3 -B k1/build.py --check
python3 -B k1/lint.py src
```

组件内部的本地导入必须位于库内。QML 使用 Qt 模块。应用可传入自己的命名空间前缀，例如 `python3 -B k1/build.py --check --host-prefixes MyProduct com.example.client`，阻止库内源码反向引用应用或构建脚本。

若项目封装了自己的控件，可用 `--adapter App` 声明 `AppButton` 这样的 QML 前缀，或用 `--adapter panel.h` 声明 Qt 适配头文件。适配器内部也要遵守同一套颜色、字体、间距、控件和动效规则。把这两个命令加入持续集成，违反规则会列出文件与原因，并以非零状态退出。布局分组、实际可读性与动效起点仍需按[设计规范](DESIGN.md#09-开发约定)在运行时检查。

Qt 工具未加入 PATH 时，使用 Qt 6 安装目录中的 `bin/qml` 和 `bin/qmltestrunner`。动效数学测试另用 `g++ -std=c++23 tests/zoom.cpp -lhyprutils -o build/zoom` 编译并运行 `build/zoom`。分发时附上 [LICENSE](LICENSE)、[NOTICE.md](NOTICE.md) 和字体许可。
