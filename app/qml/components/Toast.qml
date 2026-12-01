import QtQuick
import Brokkr

// A short message at the bottom of the window that fades after a few seconds.
Rectangle {
    id: toast
    function show(message) {
        label.text = message
        opacity = 1
        hideTimer.restart()
    }

    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    anchors.bottomMargin: Theme.size.paddingLarge
    width: Math.min(label.implicitWidth + 2 * Theme.size.paddingLarge, parent.width - 4 * Theme.size.paddingLarge)
    height: label.implicitHeight + 2 * Theme.size.padding
    radius: Theme.size.radiusLarge
    color: Theme.color.overlay
    border.width: Theme.size.border
    border.color: Theme.color.border
    opacity: 0
    visible: opacity > 0
    z: 100
    Behavior on opacity { NumberAnimation { duration: 200 } }

    Text {
        id: label
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.size.paddingLarge
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: Theme.color.text
        font.family: Theme.font.family
        font.pixelSize: Theme.font.body
    }
    Timer { id: hideTimer; interval: 6000; onTriggered: toast.opacity = 0 }
    MouseArea { anchors.fill: parent; onClicked: toast.opacity = 0 }
}
