import QtQuick
import QtQuick.Layouts
import Brokkr

// The name, the four pages, and what the engine is doing.
Rectangle {
    id: bar
    property int page: 0
    signal pageRequested(int page)

    implicitHeight: Theme.size.toolbarHeight
    color: Theme.color.pane

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: Theme.size.border
        color: Theme.color.divider
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.size.paddingLarge
        anchors.rightMargin: Theme.size.paddingLarge
        spacing: Theme.size.gapLarge

        Text {
            text: "Brokkr"
            color: Theme.color.accent
            font.family: Theme.font.family
            font.pixelSize: Theme.font.heading
            font.weight: Font.Bold
        }

        Row {
            Layout.fillHeight: true
            spacing: Theme.size.gapSmall
            Repeater {
                model: [
                    { label: "Create", glyph: Icons.create },
                    { label: "Gallery", glyph: Icons.gallery },
                    { label: "Models", glyph: Icons.models },
                    { label: "Settings", glyph: Icons.settings }
                ]
                delegate: Item {
                    id: tab
                    required property var modelData
                    required property int index
                    readonly property bool current: bar.page === index
                    width: tabButton.implicitWidth
                    height: parent.height
                    AppButton {
                        id: tabButton
                        anchors.verticalCenter: parent.verticalCenter
                        variant: "subtle"
                        text: tab.modelData.label
                        glyph: tab.modelData.glyph
                        onClicked: bar.pageRequested(tab.index)
                    }
                    Rectangle {
                        visible: tab.current
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                        height: Theme.size.markerWidth
                        radius: height / 2
                        color: Theme.color.accent
                    }
                }
            }
        }

        Item { Layout.fillWidth: true }

        // The engine: idle (not running), loading, working, or holding a model in VRAM.
        Row {
            spacing: Theme.size.gap
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.size.gap; height: width; radius: width / 2
                color: generator.state === "stopped" ? Theme.color.textFaint
                     : generator.busy ? Theme.color.accent : Theme.color.success
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: generator.state === "stopped" ? "GPU free"
                    : generator.state === "starting" ? "Starting the engine"
                    : generator.state === "loading" ? "Loading the model"
                    : generator.busy ? "Working" : "Model loaded"
                color: Theme.color.textMuted
                font.family: Theme.font.family
                font.pixelSize: Theme.font.small
            }
            AppButton {
                visible: generator.state === "ready"
                anchors.verticalCenter: parent.verticalCenter
                variant: "subtle"
                text: "Free the GPU"
                tip: "End the engine now, so games and other apps get all of the graphics card's memory back. The next picture loads the model again."
                onClicked: generator.freeGpu()
            }
        }
    }
}
