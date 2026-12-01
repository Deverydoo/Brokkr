import QtQuick
import Brokkr

// A small coloured tag: Badge { text: "Edits"; tint: Theme.color.abilityEdit }
Rectangle {
    id: badge
    property string text
    property color tint: Theme.color.textMuted

    implicitHeight: Theme.size.tagHeight
    implicitWidth: label.implicitWidth + 2 * Theme.size.gap
    radius: Theme.size.radiusSmall
    color: Qt.rgba(tint.r, tint.g, tint.b, 0.16)

    Text {
        id: label
        anchors.centerIn: parent
        text: badge.text
        color: badge.tint
        font.family: Theme.font.family
        font.pixelSize: Theme.font.small
        font.weight: Theme.font.strong
    }
}
