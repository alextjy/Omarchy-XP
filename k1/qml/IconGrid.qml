pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C
import "Tokens.js" as K1

GridView {
    id: grid
    property QtObject metrics: Theme
    property bool labels: true
    property bool compact: false
    property int inset: metrics.space(K1.inset)
    property string query
    readonly property string currentName: model[currentIndex] ?? ""
    readonly property int iconSize: compact ? 32 : 56
    readonly property int columns: Math.max(1, Math.floor((width - 2 * inset) / metrics.space(compact ? 88 : 112)))
    property var names: Icons.names
    signal preview(string name, rect bounds)
    model: names.filter(name => name.toLowerCase().includes(query.trim().toLowerCase()))
    cellWidth: Math.max(1, Math.floor((width - 2 * inset) / columns))
    cellHeight: metrics.space(iconSize + 2 * K1.gap + (labels ? K1.pad : 0))
    leftMargin: Math.round((width - columns * cellWidth) / 2)
    topMargin: metrics.space(K1.inset)
    bottomMargin: topMargin
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    activeFocusOnTab: true
    keyNavigationEnabled: true
    highlightMoveDuration: 0
    onModelChanged: {
        currentIndex = model.length ? 0 : -1
        positionViewAtBeginning()
    }
    onCountChanged: if (count && currentIndex < 0) currentIndex = 0
    Keys.onReturnPressed: previewCurrent()
    Keys.onEnterPressed: previewCurrent()
    Keys.onSpacePressed: previewCurrent()
    function previewCurrent() {
        if (!currentName) return
        positionViewAtIndex(currentIndex, GridView.Contain)
        currentItem?.open()
    }

    C.ScrollBar.vertical: ScrollBar {
        metrics: grid.metrics
        lineHeight: grid.cellHeight
    }
    delegate: C.AbstractButton {
        id: cell
        required property string modelData
        required property int index
        width: grid.cellWidth
        height: grid.cellHeight
        readonly property bool selected: GridView.isCurrentItem
        Accessible.role: Accessible.ListItem
        Accessible.name: modelData
        Accessible.selectable: true
        Accessible.selected: selected
        Accessible.onPressAction: if (enabled && visible) click()
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        function open() {
            grid.preview(modelData, artwork.mapToItem(null, 0, 0, artwork.width, artwork.height))
        }
        onClicked: {
            grid.currentIndex = index
            grid.forceActiveFocus(Qt.MouseFocusReason)
        }
        onDoubleClicked: open()
        background: Selection {
            metrics: grid.metrics
            selected: cell.selected
            pressed: cell.down
            hovered: cell.hovered
            FocusRing {
                anchors.fill: parent
                anchors.margins: 2
                visible: cell.selected && grid.activeFocus
                ink: K1.focus
            }
        }
        contentItem: Item {
            Icon {
                id: artwork
                metrics: grid.metrics
                name: cell.modelData
                size: grid.iconSize
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: grid.labels ? -grid.metrics.space(K1.inset) : 0
            }
            Text {
                id: label
                visible: grid.labels
                anchors { top: artwork.bottom; topMargin: grid.metrics.space(K1.tight) }
                width: parent.width
                color: cell.selected ? K1.activeText : K1.text
                font.family: grid.metrics.font.family
                font.pixelSize: grid.metrics.font.caption
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: cell.modelData
                Accessible.ignored: true
            }
            Tip {
                metrics: grid.metrics
                text: cell.modelData
                visible: cell.hovered && (!grid.labels || label.truncated)
            }
        }
    }
}
