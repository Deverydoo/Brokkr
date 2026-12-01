import QtQuick
import QtQuick.Controls.Basic
import Brokkr

// A drop-down list in the theme's colours.
ComboBox {
    id: control
    implicitHeight: Theme.size.fieldHeight
    font.family: Theme.font.family
    font.pixelSize: Theme.font.body
    hoverEnabled: true

    contentItem: Text {
        leftPadding: Theme.size.padding
        rightPadding: control.indicator.width + Theme.size.gap
        text: control.displayText
        font: control.font
        color: control.enabled ? Theme.color.text : Theme.color.textFaint
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Glyph {
        x: control.width - width - Theme.size.padding
        y: (control.height - height) / 2
        text: Icons.chevronDown
        font.pixelSize: Theme.size.iconSmall
        color: Theme.color.textMuted
    }
    background: Rectangle {
        radius: Theme.size.radius
        color: control.down ? Theme.color.pressed : control.hovered ? Theme.color.hover : Theme.color.raised
        border.width: Theme.size.border
        border.color: control.visualFocus ? Theme.color.focus : control.hovered ? Theme.color.borderStrong : Theme.color.border
    }
    delegate: ItemDelegate {
        id: item
        required property int index
        required property var modelData
        width: control.width
        height: Theme.size.fieldHeight
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            text: control.textRole ? item.modelData[control.textRole] : item.modelData
            color: Theme.color.text
            font: control.font
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle { color: item.highlighted ? Theme.color.hover : "transparent" }
    }
    popup: Popup {
        y: control.height + Theme.size.gapSmall
        width: control.width
        padding: Theme.size.gapSmall
        implicitHeight: Math.min(contentItem.implicitHeight + 2 * padding, 420)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollBar.vertical: AppScrollBar {}
        }
        background: Rectangle {
            radius: Theme.size.radius
            color: Theme.color.overlay
            border.width: Theme.size.border
            border.color: Theme.color.border
        }
    }
}
