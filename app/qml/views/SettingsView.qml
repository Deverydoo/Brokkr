import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Brokkr

// Theme, folders, the Hugging Face token, and when to give the GPU back.
Item {
    id: root

    FolderDialog {
        id: modelsDialog
        title: "Where to keep models"
        currentFolder: "file:///" + settings.modelsFolder
        onAccepted: { generator.freeGpu(); settings.modelsFolder = settings.toLocalPath(selectedFolder) }
    }
    FolderDialog {
        id: outputDialog
        title: "Where to save pictures"
        currentFolder: "file:///" + settings.outputFolder
        onAccepted: settings.outputFolder = settings.toLocalPath(selectedFolder)
    }

    component Heading: Text {
        color: Theme.color.text
        font.family: Theme.font.family
        font.pixelSize: Theme.font.title
        font.weight: Theme.font.strong
        Layout.topMargin: Theme.size.gapLarge
    }
    component Note: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.color.textMuted
        font.family: Theme.font.family
        font.pixelSize: Theme.font.body
    }
    component FolderRow: RowLayout {
        property string path
        signal change()
        Layout.fillWidth: true
        spacing: Theme.size.gap
        AppTextField { Layout.fillWidth: true; readOnly: true; text: parent.path }
        AppButton { text: "Change"; onClicked: parent.change() }
        IconButton { glyph: Icons.folder; tip: "Open the folder"; onClicked: settings.openFolder(parent.path) }
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        ScrollBar.vertical: AppScrollBar {}

        ColumnLayout {
            width: Math.min(scroll.availableWidth - 2 * Theme.size.paddingLarge, Theme.size.contentMaxWidth)
            x: (scroll.availableWidth - width) / 2
            spacing: Theme.size.gap

            Text {
                Layout.topMargin: Theme.size.paddingLarge
                text: "Settings"
                color: Theme.color.text
                font.family: Theme.font.family
                font.pixelSize: Theme.font.heading
                font.weight: Theme.font.strong
            }

            // Theme
            Heading { text: "Look" }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.size.gap
                Repeater {
                    model: Theme.available
                    delegate: Rectangle {
                        id: swatch
                        required property var modelData
                        readonly property bool current: settings.theme === modelData.name
                        width: 180; height: 96
                        radius: Theme.size.radiusLarge
                        color: modelData.color.window
                        border.width: current ? Theme.size.focusWidth : Theme.size.border
                        border.color: current ? Theme.color.accent : Theme.color.border
                        Column {
                            anchors.fill: parent
                            anchors.margins: Theme.size.padding
                            spacing: Theme.size.gap
                            Text {
                                text: swatch.modelData.name
                                color: swatch.modelData.color.text
                                font.family: Theme.font.family
                                font.pixelSize: Theme.font.title
                                font.weight: Theme.font.strong
                            }
                            Row {
                                spacing: Theme.size.gapSmall
                                Repeater {
                                    model: [swatch.modelData.color.pane, swatch.modelData.color.raised,
                                            swatch.modelData.color.accent, swatch.modelData.color.textMuted]
                                    delegate: Rectangle {
                                        required property color modelData
                                        width: 24; height: 24; radius: Theme.size.radiusSmall
                                        color: modelData
                                        border.width: Theme.size.border
                                        border.color: swatch.modelData.color.border
                                    }
                                }
                            }
                        }
                        TapHandler { onTapped: settings.theme = swatch.modelData.name }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
            }

            // Folders
            Heading { text: "Folders" }
            Note { text: "Models (they're large: a few to over 20 GB each). Point this at an existing ComfyUI models folder to use its files." }
            FolderRow { path: settings.modelsFolder; onChange: modelsDialog.open() }
            Note { text: "Pictures and videos you make" }
            FolderRow { path: settings.outputFolder; onChange: outputDialog.open() }

            // Hugging Face
            Heading { text: "Hugging Face account" }
            Note {
                text: "Only needed for models whose makers ask you to accept their terms first. Make a read-only access token at "
                      + "huggingface.co/settings/tokens and paste it here. It's stored encrypted for your Windows account "
                      + "and only ever sent to huggingface.co."
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.size.gap
                AppTextField {
                    id: token
                    Layout.fillWidth: true
                    echoMode: TextInput.Password
                    placeholderText: settings.hasHfToken ? "A token is saved" : "hf_..."
                }
                AppButton {
                    text: "Save"
                    enabled: token.text.trim() !== ""
                    onClicked: { settings.setHfToken(token.text); token.text = "" }
                }
                AppButton {
                    visible: settings.hasHfToken
                    variant: "danger"
                    text: "Remove"
                    onClicked: settings.setHfToken("")
                }
            }

            // Upscaling
            Heading { text: "Upscaling" }
            Note { text: "How much bigger Upscale makes a picture. 4× turns a 1024 × 1024 picture into 4096 × 4096, a 20-40 MB file." }
            Row {
                spacing: Theme.size.gapSmall
                Repeater {
                    model: [2, 4]
                    delegate: AppButton {
                        required property int modelData
                        text: modelData + "×"
                        variant: settings.upscaleBy === modelData ? "primary" : "normal"
                        onClicked: settings.upscaleBy = modelData
                    }
                }
            }

            // GPU
            Heading { text: "Graphics card" }
            Note {
                text: "Brokkr keeps the model in graphics memory between pictures, so the next one starts at once. "
                      + "After this long without making anything it lets go, so games and other apps get the memory back."
            }
            RowLayout {
                spacing: Theme.size.gap
                NumberField {
                    Layout.preferredWidth: 220
                    label: "Free the GPU after (minutes, 0 = never)"
                    value: settings.idleUnloadMinutes; from: 0; to: 240
                    onValueModified: (v) => settings.idleUnloadMinutes = v
                }
                AppButton {
                    Layout.alignment: Qt.AlignBottom
                    text: "Free it now"
                    enabled: generator.state === "ready"
                    onClicked: generator.freeGpu()
                }
            }

            // About
            Heading { text: "About" }
            Note {
                text: "Brokkr " + Qt.application.version + (generator.engineInfo !== "" ? " · " + generator.engineInfo : "")
                      + "\nOpen source under the Apache 2.0 licence. Each model has its own licence, shown on the Models page."
            }
            RowLayout {
                Layout.bottomMargin: Theme.size.paddingLarge
                spacing: Theme.size.gap
                AppButton { text: "Open the log folder"; glyph: Icons.folder; onClicked: settings.openFolder(logFolder) }
                AppButton { text: "Brokkr on GitHub"; glyph: Icons.link; onClicked: Qt.openUrlExternally("https://github.com/Deverydoo/Brokkr") }
            }
        }
    }
}
