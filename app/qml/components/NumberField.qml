import QtQuick
import QtQuick.Layouts
import Brokkr

// A labelled number: "Steps [ 8 ]". Typing, the mouse wheel and the arrow
// keys change it; `edited` marks a value that differs from the model's default.
ColumnLayout {
    id: root
    property string label
    property real value: 0
    property real from: 0
    property real to: 100
    property real stepSize: 1
    property int decimals: 0
    property bool edited: false
    property string tip: ""
    signal valueModified(real value)

    spacing: Theme.size.gapSmall

    function commit(v) {
        const clamped = Math.max(from, Math.min(to, v))
        const rounded = Number(clamped.toFixed(decimals))
        if (rounded !== value) root.valueModified(rounded)
        field.text = rounded.toFixed(decimals)
    }

    Text {
        text: root.label
        color: Theme.color.textMuted
        font.family: Theme.font.family
        font.pixelSize: Theme.font.small
    }
    AppTextField {
        id: field
        Layout.fillWidth: true
        edited: root.edited
        text: root.value.toFixed(root.decimals)
        horizontalAlignment: TextInput.AlignRight
        validator: DoubleValidator { bottom: root.from; top: root.to; decimals: root.decimals }
        onEditingFinished: root.commit(Number(text))
        Keys.onUpPressed: root.commit(root.value + root.stepSize)
        Keys.onDownPressed: root.commit(root.value - root.stepSize)
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: (e) => root.commit(root.value + (e.angleDelta.y > 0 ? 1 : -1) * root.stepSize)
        }
        Connections {
            target: root
            function onValueChanged() { if (!field.activeFocus) field.text = root.value.toFixed(root.decimals) }
        }
        AppToolTip {
            visible: field.hovered && root.tip !== ""
            text: root.tip
        }
    }
}
