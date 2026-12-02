import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Brokkr

// The catalog: what each model is good at, its licence, its size, and the
// download. Shared files (text encoders, decoders) are fetched once.
Item {
    id: root
    property string confirmRemove: ""

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        spacing: Theme.size.gap
        model: catalog
        ScrollBar.vertical: AppScrollBar {}

        header: ColumnLayout {
            width: Math.min(list.width - 2 * Theme.size.paddingLarge, Theme.size.contentMaxWidth)
            x: (list.width - width) / 2
            spacing: Theme.size.gap
            Item { implicitHeight: Theme.size.gap }
            Text {
                text: "Models"
                color: Theme.color.text
                font.family: Theme.font.family
                font.pixelSize: Theme.font.heading
                font.weight: Theme.font.strong
            }
            Text {
                Layout.fillWidth: true
                Layout.bottomMargin: Theme.size.gap
                wrapMode: Text.Wrap
                text: "Everything runs on your graphics card; nothing you make leaves this PC. Models are kept in "
                      + settings.modelsFolder + " (change it in Settings)."
                color: Theme.color.textMuted
                font.family: Theme.font.family
                font.pixelSize: Theme.font.body
            }
        }

        // A full-width row holding the centred card (ListView places its delegates at x 0).
        delegate: Item {
            id: row
            required property string modelId
            required property string name
            required property string family
            required property string description
            required property var abilities
            required property int vramGb
            required property string licenseName
            required property string licenseUrl
            required property bool commercial
            required property string sizeText
            required property string modelState
            required property real progress
            required property string progressText
            required property string error
            width: list.width
            implicitHeight: card.implicitHeight

        Rectangle {
            id: card
            readonly property string modelId: row.modelId
            readonly property string name: row.name
            readonly property string family: row.family
            readonly property string description: row.description
            readonly property var abilities: row.abilities
            readonly property int vramGb: row.vramGb
            readonly property string licenseName: row.licenseName
            readonly property string licenseUrl: row.licenseUrl
            readonly property bool commercial: row.commercial
            readonly property string sizeText: row.sizeText
            readonly property string modelState: row.modelState
            readonly property real progress: row.progress
            readonly property string progressText: row.progressText
            readonly property string error: row.error

            width: Math.min(list.width - 2 * Theme.size.paddingLarge, Theme.size.contentMaxWidth)
            anchors.horizontalCenter: parent.horizontalCenter
            implicitHeight: body.implicitHeight + 2 * Theme.size.padding
            radius: Theme.size.radiusLarge
            color: Theme.color.pane
            border.width: Theme.size.border
            border.color: card.modelState === "installed" ? Theme.color.border : Theme.color.divider

            ColumnLayout {
                id: body
                anchors.fill: parent
                anchors.margins: Theme.size.padding
                anchors.leftMargin: Theme.size.paddingLarge
                anchors.rightMargin: Theme.size.paddingLarge
                spacing: Theme.size.gap

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.size.gap
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: card.name
                            color: Theme.color.text
                            font.family: Theme.font.family
                            font.pixelSize: Theme.font.title
                            font.weight: Theme.font.strong
                        }
                        Text {
                            text: card.family
                            color: Theme.color.textFaint
                            font.family: Theme.font.family
                            font.pixelSize: Theme.font.small
                        }
                    }
                    // The action for the model's state.
                    AppButton {
                        visible: card.modelState === "missing" || card.modelState === "partial"
                        variant: "primary"
                        text: card.modelState === "partial" ? "Finish download" : "Download"
                        glyph: Icons.download
                        enabled: !catalog.busy
                        tip: catalog.busy ? "One download at a time" : ""
                        onClicked: catalog.download(card.modelId)
                    }
                    AppButton {
                        visible: card.modelState === "downloading"
                        text: "Cancel"
                        onClicked: catalog.cancelDownload()
                    }
                    Row {
                        visible: card.modelState === "installed"
                        spacing: Theme.size.gap
                        Badge { anchors.verticalCenter: parent.verticalCenter; text: "Ready"; tint: Theme.color.success }
                        AppButton {
                            variant: root.confirmRemove === card.modelId ? "danger" : "subtle"
                            text: root.confirmRemove === card.modelId ? "Remove it" : "Remove"
                            enabled: !generator.busy
                            tip: "Delete its files (a file another model also uses stays)"
                            onClicked: {
                                if (root.confirmRemove === card.modelId) { generator.freeGpu(); catalog.remove(card.modelId); root.confirmRemove = "" }
                                else root.confirmRemove = card.modelId
                            }
                        }
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.size.gapSmall
                    Badge { visible: card.abilities.indexOf("text") >= 0; text: "From a prompt"; tint: Theme.color.abilityText }
                    Badge { visible: card.abilities.indexOf("edit") >= 0; text: "Edits pictures"; tint: Theme.color.abilityEdit }
                    Badge { visible: (card.abilities.indexOf("img2img") >= 0 || card.abilities.indexOf("video-start") >= 0); text: "Starts from a picture"; tint: Theme.color.abilityText }
                    Badge { visible: card.abilities.indexOf("video") >= 0 || card.abilities.indexOf("video-start") >= 0; text: "Video"; tint: Theme.color.abilityVideo }
                    Badge { visible: card.abilities.indexOf("sound") >= 0; text: "With sound"; tint: Theme.color.abilityVideo }
                    Badge { visible: card.abilities.indexOf("upscale") >= 0; text: "Makes pictures bigger"; tint: Theme.color.abilityUpscale }
                    Badge {
                        text: card.commercial ? "Commercial use OK" : "Personal use"
                        tint: card.commercial ? Theme.color.success : Theme.color.warning
                    }
                }

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: card.description
                    color: Theme.color.textMuted
                    font.family: Theme.font.family
                    font.pixelSize: Theme.font.body
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.size.gapLarge
                    Text {
                        text: card.sizeText + " download · needs about " + card.vramGb + " GB of graphics memory"
                        color: Theme.color.textFaint
                        font.family: Theme.font.family
                        font.pixelSize: Theme.font.small
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: "Licence: " + card.licenseName
                        color: Theme.color.textFaint
                        font.family: Theme.font.family
                        font.pixelSize: Theme.font.small
                        font.underline: licenseHover.hovered
                        elide: Text.ElideRight
                        Layout.maximumWidth: card.width / 2
                        HoverHandler { id: licenseHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: Qt.openUrlExternally(card.licenseUrl) }
                    }
                }

                ColumnLayout {
                    visible: card.modelState === "downloading"
                    Layout.fillWidth: true
                    spacing: Theme.size.gapSmall
                    ProgressLine { Layout.fillWidth: true; value: card.progressText === "Starting" ? -1 : card.progress }
                    Text {
                        text: card.progressText
                        color: Theme.color.textMuted
                        font.family: Theme.font.family
                        font.pixelSize: Theme.font.small
                    }
                }
                Banner {
                    visible: card.error !== ""
                    Layout.fillWidth: true
                    kind: "error"
                    text: card.error
                }
            }
        }
        }
        footer: Item { implicitHeight: Theme.size.paddingLarge }
    }
}
