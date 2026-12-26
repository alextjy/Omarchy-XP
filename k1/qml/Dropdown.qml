pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C
import QtQuick.Templates as T
import "Tokens.js" as K1

// Non-editable choice. Let the template own type-ahead, keyboard focus,
// highlightedIndex and activation for both string and role-based models.
T.ComboBox {
    id: choice
    property QtObject metrics: Theme
    property int rowHeight: metrics.space(K1.navHeight)
    implicitWidth: metrics.space(K1.rail)
    implicitHeight: metrics.space(K1.buttonHeight)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    leftPadding: metrics.space(K1.gap)
    rightPadding: leftPadding + indicator.width
    background: Rectangle {
        color: choice.enabled ? K1.paper : K1.dialog
        border.color: choice.activeFocus ? K1.accent : choice.enabled ? K1.field : K1.line
        border.width: choice.activeFocus ? 2 : 1
    }
    indicator: DropArrow {
        metrics: choice.metrics
        x: choice.width - width - 1
        y: 1
        height: choice.height - 2
        down: choice.down
        hot: choice.hovered
    }
    contentItem: Text {
        id: value
        text: choice.displayText
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.family: choice.metrics.font.family
        font.pixelSize: choice.metrics.font.body
        color: choice.enabled ? K1.text : K1.disabled
        verticalAlignment: Text.AlignVCenter
        Tip {
            metrics: choice.metrics
            text: value.text
            visible: value.truncated && choice.hovered && !choice.down
        }
    }
    delegate: T.ItemDelegate {
        id: option
        required property int index
        width: options.width - (bar.visible ? bar.width : 0)
        height: choice.rowHeight
        horizontalPadding: choice.metrics.space(K1.gap)
        highlighted: index === choice.highlightedIndex
        text: choice.textAt(index)
        hoverEnabled: true
        contentItem: Text {
            id: label
            text: option.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: option.highlighted ? K1.selectedText : K1.text
            font: value.font
            verticalAlignment: Text.AlignVCenter
            Tip {
                metrics: choice.metrics
                text: label.text
                visible: label.truncated && option.hovered
            }
        }
        background: Selection {
            metrics: choice.metrics
            selected: option.highlighted
            hovered: option.hovered
            pressed: option.down
        }
    }
    popup: T.Popup {
        y: choice.height - 1
        width: choice.width
        padding: 1
        margins: choice.metrics.space(K1.tight)
        implicitHeight: Math.min(8, choice.count) * choice.rowHeight + topPadding + bottomPadding
        background: Rectangle { color: K1.paper; border.color: K1.field }
        contentItem: ListView {
            id: options
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: choice.popup.visible ? choice.delegateModel : null
            currentIndex: choice.highlightedIndex
            highlightMoveDuration: 0
            C.ScrollBar.vertical: ScrollBar {
                id: bar
                metrics: choice.metrics
                lineHeight: choice.rowHeight
            }
        }
    }
}
