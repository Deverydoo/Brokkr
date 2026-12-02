import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Brokkr

// Every picture in the output folder, newest first, and what made each one.
Item {
    id: root
    signal reuse(var info)
    signal useAsReference(string path)

    property string selected: ""
    property bool selectNext: false     // an upscale started here: select its result
    readonly property bool selectedIsVideo: selected.toLowerCase().endsWith(".mp4")
    readonly property var info: selected !== "" ? gallery.info(selected) : ({})

    Connections {
        target: generator
        function onImageSaved(path) { if (root.selectNext) { root.selectNext = false; root.selected = path } }
        function onStateChanged() { if (!generator.busy) root.selectNext = false }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            GridView {
                id: grid
                anchors.fill: parent
                anchors.margins: Theme.size.padding
                clip: true
                cellWidth: Math.floor(width / Math.max(1, Math.floor(width / (Theme.size.tileSize + Theme.size.gap))))
                cellHeight: cellWidth
                model: gallery
                ScrollBar.vertical: AppScrollBar {}
                delegate: Item {
                    id: cell
                    required property string path
                    required property url url
                    required property bool isVideo
                    width: grid.cellWidth
                    height: grid.cellHeight
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: Theme.size.gapSmall
                        radius: Theme.size.radius
                        color: Theme.color.raised
                        border.width: Theme.size.focusWidth
                        border.color: root.selected === cell.path ? Theme.color.accent
                                    : hover.hovered ? Theme.color.borderStrong : "transparent"
                        Image {
                            anchors.fill: parent
                            anchors.margins: Theme.size.focusWidth
                            source: cell.isVideo ? "image://videoposter/" + encodeURIComponent(cell.path) : cell.url
                            sourceSize.width: Theme.size.tileSize * 1.5
                            sourceSize.height: Theme.size.tileSize * 1.5
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                        Rectangle {     // marks a video
                            visible: cell.isVideo
                            anchors { left: parent.left; bottom: parent.bottom; margins: Theme.size.gap }
                            width: Theme.size.iconLarge; height: width; radius: width / 2
                            color: Theme.color.scrim
                            Glyph { anchors.centerIn: parent; text: Icons.play; color: Theme.color.text }
                        }
                        HoverHandler { id: hover }
                        TapHandler {
                            onTapped: root.selected = cell.path
                            onDoubleTapped: root.reuse(gallery.info(cell.path))
                        }
                    }
                }
            }
            Column {
                visible: gallery.count === 0
                anchors.centerIn: parent
                spacing: Theme.size.gap
                Glyph {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Icons.gallery
                    font.pixelSize: Theme.size.iconLarge * 2
                    color: Theme.color.textFaint
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Nothing here yet. What you make is saved to " + settings.outputFolder
                    color: Theme.color.textFaint
                    font.family: Theme.font.family
                    font.pixelSize: Theme.font.body
                }
            }
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: Theme.size.border; color: Theme.color.divider; visible: root.selected !== "" }

        // Details of the selected picture.
        Rectangle {
            visible: root.selected !== ""
            Layout.fillHeight: true
            Layout.preferredWidth: Theme.size.detailsWidth
            color: Theme.color.pane

            ScrollView {
                id: details
                anchors.fill: parent
                contentWidth: availableWidth
                ScrollBar.vertical: AppScrollBar {}

                ColumnLayout {
                    width: details.availableWidth
                    spacing: Theme.size.gapLarge

                    VideoView {
                        visible: root.selectedIsVideo
                        Layout.fillWidth: true
                        Layout.preferredHeight: width * 9 / 16
                        Layout.topMargin: Theme.size.paddingLarge
                        Layout.leftMargin: Theme.size.paddingLarge
                        Layout.rightMargin: Theme.size.paddingLarge
                        source: root.selectedIsVideo ? root.selected : ""
                        playing: visible
                    }
                    Image {
                        visible: !root.selectedIsVideo
                        Layout.fillWidth: true
                        Layout.preferredHeight: width
                        Layout.topMargin: Theme.size.paddingLarge
                        Layout.leftMargin: Theme.size.paddingLarge
                        Layout.rightMargin: Theme.size.paddingLarge
                        source: root.selected !== "" && !root.selectedIsVideo ? "file:///" + root.selected : ""
                        sourceSize.width: Theme.size.detailsWidth * 2
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }

                    Flow {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.size.paddingLarge
                        Layout.rightMargin: Theme.size.paddingLarge
                        spacing: Theme.size.gapSmall
                        AppButton {
                            text: "Use these settings"
                            glyph: Icons.reuse
                            enabled: root.info.prompt !== undefined
                            tip: "Back to Create with this picture's model, prompt, size and seed"
                            onClicked: root.reuse(root.info)
                        }
                        AppButton {
                            visible: root.selectedIsVideo
                            text: "Open"
                            glyph: Icons.play
                            tip: "Play it in your video player, with sound"
                            onClicked: gallery.openExternally(root.selected)
                        }
                        UpscaleButton {
                            visible: !root.selectedIsVideo
                            path: root.selected
                            onStarted: root.selectNext = true
                        }
                        AppButton {
                            visible: !root.selectedIsVideo
                            text: "Work from it"
                            glyph: Icons.add
                            tip: "Use it as a reference picture on the Create page"
                            onClicked: root.useAsReference(root.selected)
                        }
                        IconButton { visible: !root.selectedIsVideo; glyph: Icons.copy; tip: "Copy the picture"; onClicked: gallery.copyImage(root.selected) }
                        IconButton { glyph: Icons.folder; tip: "Show in its folder"; onClicked: gallery.reveal(root.selected) }
                        IconButton {
                            glyph: Icons.remove
                            tip: "Move to the Recycle Bin"
                            onClicked: { if (gallery.remove(root.selected)) root.selected = "" }
                        }
                    }

                    ColumnLayout {      // an upscale running from here
                        visible: root.selectNext && generator.busy
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.size.paddingLarge
                        Layout.rightMargin: Theme.size.paddingLarge
                        spacing: Theme.size.gapSmall
                        ProgressLine { Layout.fillWidth: true; value: generator.progress }
                        Text {
                            text: generator.status
                            color: Theme.color.textMuted
                            font.family: Theme.font.family
                            font.pixelSize: Theme.font.small
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.size.paddingLarge
                        Layout.rightMargin: Theme.size.paddingLarge
                        Layout.bottomMargin: Theme.size.paddingLarge
                        spacing: Theme.size.gap
                        visible: root.info.prompt !== undefined

                        SectionHeading { text: "Prompt" }
                        TextEdit {
                            Layout.fillWidth: true
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            text: root.info.prompt || ""
                            color: Theme.color.text
                            selectionColor: Theme.color.accentSoft
                            font.family: Theme.font.family
                            font.pixelSize: Theme.font.body
                        }
                        SectionHeading { text: "Leave out"; visible: !!root.info.negative }
                        Text {
                            visible: !!root.info.negative
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: root.info.negative || ""
                            color: Theme.color.textMuted
                            font.family: Theme.font.family
                            font.pixelSize: Theme.font.body
                        }
                        SectionHeading { text: "Made with" }
                        Repeater {
                            model: [
                                ["Model", root.info.modelName],
                                ["Size", root.info.width ? root.info.width + " × " + root.info.height : undefined],
                                ["Steps", root.info.steps],
                                ["Guidance", root.info.guidance > 1 ? root.info.guidance : undefined],
                                ["Length", root.info.frames ? (root.info.frames / (root.info.fps || 24)).toFixed(1) + " s (" + root.info.frames + " frames at " + root.info.fps + " fps)" : undefined],
                                ["Seed", root.info.seed],
                                ["Changed by", root.info.strength],
                                ["LoRAs", root.info.loras ? root.info.loras.map((l) => l.name + " (" + l.strength + ")").join(", ") : undefined],
                                ["Upscaled", root.info.upscaled ? root.info.upscaled.scale + "× with " + root.info.upscaled.by
                                             + " (" + root.info.upscaled.width + " × " + root.info.upscaled.height + ")" : undefined]
                            ]
                            delegate: RowLayout {
                                required property var modelData
                                visible: modelData[1] !== undefined && modelData[1] !== ""
                                Layout.fillWidth: true
                                Text {
                                    Layout.preferredWidth: 90
                                    text: parent.modelData[0]
                                    color: Theme.color.textFaint
                                    font.family: Theme.font.family
                                    font.pixelSize: Theme.font.body
                                }
                                TextEdit {
                                    Layout.fillWidth: true
                                    readOnly: true
                                    selectByMouse: true
                                    text: String(parent.modelData[1])
                                    color: Theme.color.text
                                    font.family: Theme.font.family
                                    font.pixelSize: Theme.font.body
                                }
                            }
                        }
                    }
                    Text {
                        visible: root.info.prompt === undefined
                        Layout.leftMargin: Theme.size.paddingLarge
                        text: "Brokkr didn't make this, so its settings aren't known."
                        color: Theme.color.textFaint
                        font.family: Theme.font.family
                        font.pixelSize: Theme.font.body
                    }
                }
            }
        }
    }
}
