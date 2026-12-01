import QtQuick
import Brokkr

// A thin progress bar. value 0..1; below 0 means "working, length unknown".
Rectangle {
    id: root
    property real value: 0
    implicitHeight: Theme.size.progressHeight
    radius: height / 2
    color: Theme.color.raised
    clip: true

    Rectangle {
        visible: root.value >= 0
        height: parent.height
        radius: parent.radius
        width: parent.width * Math.max(0, Math.min(1, root.value))
        color: Theme.color.accent
        Behavior on width { NumberAnimation { duration: 150 } }
    }
    Rectangle {     // unknown length: a sliding segment
        visible: root.value < 0
        height: parent.height
        radius: parent.radius
        width: parent.width / 4
        color: Theme.color.accent
        NumberAnimation on x {
            running: root.value < 0 && root.visible
            from: -root.width / 4; to: root.width
            duration: 1200; loops: Animation.Infinite
        }
    }
}
