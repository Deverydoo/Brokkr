import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Brokkr

// The Create page: the settings on the left, the picture on the right.
Item {
    id: root
    signal getModels()

    // ---- The form ----------------------------------------------------------
    readonly property var models: catalog.installed
    property string modelId: ""
    readonly property var model: {
        for (let i = 0; i < models.length; ++i) if (models[i].id === modelId) return models[i]
        return models.length > 0 ? models[0] : null
    }
    readonly property var ui: model ? (model.ui || {}) : {}
    readonly property var defaults: model ? (model.defaults || {}) : {}
    readonly property bool isVideo: model !== null && model.kind === "video"
    readonly property bool canEdit: model !== null && (ui.maxRefs || 0) > 0
    readonly property bool canStartFrom: model !== null && ((model.abilities || []).indexOf("img2img") >= 0
                                                            || (model.abilities || []).indexOf("video-start") >= 0)
    readonly property int fps: defaults.fps || 24
    property real seconds: 2

    readonly property var aspects: [
        { label: "1:1", w: 1, h: 1 }, { label: "4:3", w: 4, h: 3 }, { label: "3:4", w: 3, h: 4 },
        { label: "3:2", w: 3, h: 2 }, { label: "2:3", w: 2, h: 3 }, { label: "16:9", w: 16, h: 9 },
        { label: "9:16", w: 9, h: 16 }
    ]
    property int aspect: 0
    property int longSide: 1024
    property int steps: 8
    property real guidance: 1.0
    property string seedText: ""
    property bool lockSeed: false
    property int count: 1
    property var refs: []
    property string initImage: ""
    property real strength: 0.75
    property var loras: []              // [{name, path, strength}]
    property string shownImage: ""      // the picture on the right ("" = the newest)

    // A LoRA's own label (the model it was made for) against this model's tags.
    // Unknown either way: assume it fits.
    function loraFits(base) {
        if (!base || !model || !model.loraTags) return true
        const b = base.toLowerCase().replace(/[^a-z0-9]/g, "")
        return model.loraTags.some((t) => b.indexOf(t) >= 0)
    }
    function addLora(item) {
        if (loras.some((l) => l.name === item.name)) return
        loras = loras.concat([{ name: item.name, path: item.path, strength: 1.0 }])
    }
    function removeLora(i) { const l = loras.slice(); l.splice(i, 1); loras = l }
    function setLoraStrength(i, v) { const l = loras.slice(); l[i] = Object.assign({}, l[i], { strength: v }); loras = l }
    // Saved LoRAs by name: the ones still in the folder come back.
    function lorasFrom(saved) {
        const out = []
        for (const s of (saved || [])) {
            const item = loraLibrary.find(s.name)
            if (item.path) out.push({ name: item.name, path: item.path, strength: s.strength !== undefined ? s.strength : 1.0 })
        }
        return out
    }

    // Sizes are multiples of 64, which every model accepts.
    function snap(v) { return Math.max(256, Math.round(v / 64) * 64) }
    readonly property int imageWidth: {
        const a = aspects[aspect]
        return a.w >= a.h ? snap(longSide) : snap(longSide * a.w / a.h)
    }
    readonly property int imageHeight: {
        const a = aspects[aspect]
        return a.h >= a.w ? snap(longSide) : snap(longSide * a.h / a.w)
    }

    function nearestAspect(w, h) {
        let best = 0, bestDiff = 99
        for (let i = 0; i < aspects.length; ++i) {
            const d = Math.abs(aspects[i].w / aspects[i].h - w / h)
            if (d < bestDiff) { bestDiff = d; best = i }
        }
        return best
    }

    function useModelDefaults() {
        steps = defaults["sample.steps"] || 20
        guidance = defaults["sample.guidance.txt_cfg"] || 1.0
        // The shape too: a video model made for 16:9 shouldn't start square.
        aspect = nearestAspect(defaults.width || 1024, defaults.height || 1024)
        longSide = Math.max(defaults.width || 1024, defaults.height || 1024)
        if (isVideo) seconds = Math.round((defaults.video_frames || 49) / fps * 2) / 2
    }
    onModelChanged: if (model) useModelDefaults()

    function addReference(path) {
        if (canStartFrom && !canEdit) { initImage = path; return }
        const max = ui.maxRefs || 1
        const list = refs.slice()
        if (list.indexOf(path) < 0) list.push(path)
        refs = list.slice(Math.max(0, list.length - max))
    }

    // From a picture's settings (Gallery > Use these settings).
    function apply(info) {
        if (info.model) {
            for (let i = 0; i < models.length; ++i)
                if (models[i].id === info.model) { modelId = info.model; break }
        }
        prompt.text = info.prompt || ""
        negative.text = info.negative || ""
        if (info.width && info.height) {
            aspect = nearestAspect(info.width, info.height)
            longSide = Math.max(info.width, info.height)
        }
        if (info.steps) steps = info.steps
        if (info.guidance) guidance = info.guidance
        if (info.seed !== undefined) { seedText = String(info.seed); lockSeed = true }
        if (info.frames && info.fps) seconds = Math.max(0.5, Math.round(info.frames / info.fps * 2) / 2)
        loras = lorasFrom(info.loras)
    }

    function form() {
        return {
            model: model ? model.id : "", prompt: prompt.text, negative: negative.text,
            width: imageWidth, height: imageHeight, steps: steps, guidance: guidance,
            seed: lockSeed && /^\d+$/.test(seedText) ? Number(seedText) : -1,
            count: count, refs: canEdit ? refs : [], initImage: canStartFrom ? initImage : "",
            strength: strength, seconds: seconds, loras: loras
        }
    }

    function generate() {
        if (generator.busy || !model) return
        if (generator.generate(form())) {
            shownImage = ""
            const f = form()
            f.aspect = aspect; f.longSide = longSide; f.lockSeed = lockSeed; f.seedText = seedText
            settings.lastForm = f
        }
    }

    Component.onCompleted: {
        const f = settings.lastForm
        if (settings.lastModel) modelId = settings.lastModel
        if (f && f.prompt !== undefined) {
            prompt.text = f.prompt || ""
            negative.text = f.negative || ""
            if (f.aspect !== undefined) aspect = f.aspect
            if (f.longSide) longSide = f.longSide
            if (f.steps) steps = f.steps
            if (f.guidance) guidance = f.guidance
            if (f.count) count = f.count
            lockSeed = !!f.lockSeed
            seedText = f.seedText || ""
            loras = lorasFrom(f.loras)
        }
    }

    // The seed of the newest picture, so it can be kept.
    Connections {
        target: generator
        function onImageSaved(path) {
            const info = gallery.info(path)
            if (!root.lockSeed && info.seed !== undefined) root.seedText = String(info.seed)
        }
    }

    FileDialog {
        id: pickImage
        title: "Choose a picture"
        nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp *.bmp)"]
        onAccepted: root.addReference(gallery.urlToPath(selectedFile))
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---- Settings ------------------------------------------------------
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: Theme.size.controlsWidth
            color: Theme.color.pane

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                ScrollView {
                    id: scroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    ScrollBar.vertical: AppScrollBar {}

                    ColumnLayout {
                        width: scroll.availableWidth
                        spacing: Theme.size.gapLarge
                        Item { implicitHeight: Theme.size.gapSmall }

                        // Model
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.size.paddingLarge
                            Layout.rightMargin: Theme.size.paddingLarge
                            spacing: Theme.size.gap
                            SectionHeading { text: "Model" }
                            Banner {
                                visible: root.models.length === 0
                                Layout.fillWidth: true
                                text: "No models yet. Download one on the Models page: Z-Image Turbo is a good first choice."
                            }
                            AppButton {
                                visible: root.models.length === 0
                                text: "Get models"
                                glyph: Icons.download
                                onClicked: root.getModels()
                            }
                            AppComboBox {
                                visible: root.models.length > 0
                                Layout.fillWidth: true
                                model: root.models
                                textRole: "name"
                                currentIndex: {
                                    for (let i = 0; i < root.models.length; ++i)
                                        if (root.model && root.models[i].id === root.model.id) return i
                                    return 0
                                }
                                onActivated: (i) => root.modelId = root.models[i].id
                            }
                            Flow {
                                visible: root.model !== null
                                Layout.fillWidth: true
                                spacing: Theme.size.gapSmall
                                Badge {
                                    visible: root.model && root.model.abilities.indexOf("text") >= 0 && !root.isVideo
                                    text: "From a prompt"; tint: Theme.color.abilityText
                                }
                                Badge {
                                    visible: root.canEdit
                                    text: "Edits pictures"; tint: Theme.color.abilityEdit
                                }
                                Badge {
                                    visible: root.isVideo
                                    text: "Video"; tint: Theme.color.abilityVideo
                                }
                                Badge {
                                    visible: root.model && root.model.abilities.indexOf("sound") >= 0
                                    text: "With sound"; tint: Theme.color.abilityVideo
                                }
                                Badge {
                                    visible: root.model && !root.model.license.commercial
                                    text: "Personal use"; tint: Theme.color.warning
                                }
                            }
                        }

                        // Prompt
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.size.paddingLarge
                            Layout.rightMargin: Theme.size.paddingLarge
                            spacing: Theme.size.gap
                            SectionHeading { text: root.canEdit && root.refs.length > 0 ? "What to change" : "Describe it" }
                            ScrollView {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Theme.size.promptHeight
                                AppTextArea {
                                    id: prompt
                                    wrapMode: TextEdit.Wrap
                                    placeholderText: root.isVideo
                                                     ? "A blacksmith hammers a glowing blade on an anvil, sparks flying, slow camera push in"
                                                     : root.canEdit && root.refs.length > 0
                                                     ? "Make the jacket red and add snow"
                                                     : "An old kitchen butcher knife with a chipped blade on a worn wooden board, soft window light"
                                    Keys.onReturnPressed: (e) => {
                                        if (e.modifiers & Qt.ControlModifier) root.generate()
                                        else e.accepted = false
                                    }
                                }
                            }
                            Text {
                                visible: root.ui.negativePrompt === true
                                text: "Leave out"
                                color: Theme.color.textMuted
                                font.family: Theme.font.family
                                font.pixelSize: Theme.font.small
                            }
                            AppTextField {
                                id: negative
                                visible: root.ui.negativePrompt === true
                                Layout.fillWidth: true
                                placeholderText: "blurry, watermark"
                            }
                        }

                        // Pictures to work from
                        ColumnLayout {
                            visible: root.canEdit || root.canStartFrom
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.size.paddingLarge
                            Layout.rightMargin: Theme.size.paddingLarge
                            spacing: Theme.size.gap
                            SectionHeading {
                                text: root.canEdit ? "Reference pictures" : "Start from a picture"
                            }
                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: Theme.color.textFaint
                                font.family: Theme.font.family
                                font.pixelSize: Theme.font.small
                                text: root.canEdit
                                      ? "Up to " + root.ui.maxRefs + ". Drop pictures here, or use one from the Gallery."
                                        + (root.ui.refsRequired ? " This model needs at least one." : "")
                                      : root.ui.startRequired ? "This model needs one: the video starts from this picture and moves the way you describe."
                                      : root.isVideo ? "Optional. The video starts from this picture and moves the way you describe."
                                      : "Optional. Brokkr keeps its layout and colours and redraws it from your description."
                            }
                            DropArea {
                                id: drop
                                Layout.fillWidth: true
                                implicitHeight: refRow.implicitHeight + 2 * Theme.size.gap
                                onDropped: (d) => { for (const u of d.urls) root.addReference(gallery.urlToPath(u)) }
                                Rectangle {
                                    anchors.fill: parent
                                    radius: Theme.size.radius
                                    color: drop.containsDrag ? Theme.color.dropTint : Theme.color.raised
                                    border.width: Theme.size.border
                                    border.color: Theme.color.border
                                }
                                Flow {
                                    id: refRow
                                    anchors.fill: parent
                                    anchors.margins: Theme.size.gap
                                    spacing: Theme.size.gap
                                    Repeater {
                                        model: root.canEdit ? root.refs : (root.initImage ? [root.initImage] : [])
                                        delegate: Item {
                                            id: thumb
                                            required property string modelData
                                            required property int index
                                            width: Theme.size.refThumb; height: width
                                            Image {
                                                anchors.fill: parent
                                                source: "file:///" + thumb.modelData
                                                sourceSize.width: width * 2
                                                fillMode: Image.PreserveAspectCrop
                                                asynchronous: true
                                            }
                                            IconButton {
                                                anchors { top: parent.top; right: parent.right }
                                                glyph: Icons.close
                                                tip: "Remove"
                                                onClicked: {
                                                    if (root.canEdit) { const l = root.refs.slice(); l.splice(thumb.index, 1); root.refs = l }
                                                    else root.initImage = ""
                                                }
                                            }
                                        }
                                    }
                                    AppButton {
                                        width: Theme.size.refThumb; height: width
                                        glyph: Icons.add
                                        tip: "Add a picture"
                                        visible: root.canEdit ? root.refs.length < (root.ui.maxRefs || 0) : root.initImage === ""
                                        onClicked: pickImage.open()
                                    }
                                }
                            }
                            NumberField {
                                visible: root.canStartFrom && !root.canEdit && !root.isVideo && root.initImage !== ""
                                Layout.fillWidth: true
                                label: "How much to change it (0.05 keeps it almost as is, 1 redraws it all)"
                                value: root.strength; from: 0.05; to: 1; stepSize: 0.05; decimals: 2
                                onValueModified: (v) => root.strength = v
                            }
                        }

                        // LoRAs
                        ColumnLayout {
                            visible: root.model !== null
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.size.paddingLarge
                            Layout.rightMargin: Theme.size.paddingLarge
                            spacing: Theme.size.gap
                            SectionHeading { text: "LoRAs" }
                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: Theme.color.textFaint
                                font.family: Theme.font.family
                                font.pixelSize: Theme.font.small
                                text: "Small add-ons that teach the model a style, a character or a subject. "
                                      + (loraLibrary.items.length === 0
                                         ? "None yet: put .safetensors files made for " + (root.model ? root.model.name : "this model")
                                           + " in " + loraLibrary.folder + "."
                                         : "Use ones made for " + (root.model ? root.model.name : "this model") + ".")
                            }
                            Repeater {
                                model: root.loras
                                delegate: ColumnLayout {
                                    id: loraRow
                                    required property var modelData
                                    required property int index
                                    readonly property var info: loraLibrary.find(modelData.name)
                                    Layout.fillWidth: true
                                    spacing: 2
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.size.gapSmall
                                        Text {
                                            Layout.fillWidth: true
                                            Layout.alignment: Qt.AlignBottom
                                            Layout.bottomMargin: Theme.size.gap
                                            text: loraRow.modelData.name
                                            elide: Text.ElideMiddle
                                            color: Theme.color.text
                                            font.family: Theme.font.family
                                            font.pixelSize: Theme.font.body
                                        }
                                        NumberField {
                                            Layout.preferredWidth: 96
                                            label: "Strength"
                                            tip: "1 is as trained. Lower softens it; above 1 often overdoes it; below 0 pushes the other way."
                                            value: loraRow.modelData.strength; from: -2; to: 2; stepSize: 0.05; decimals: 2
                                            edited: loraRow.modelData.strength !== 1
                                            onValueModified: (v) => root.setLoraStrength(loraRow.index, v)
                                        }
                                        IconButton {
                                            Layout.alignment: Qt.AlignBottom
                                            glyph: Icons.close
                                            tip: "Take it off"
                                            onClicked: root.removeLora(loraRow.index)
                                        }
                                    }
                                    Text {
                                        visible: !!loraRow.info.trigger
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                        text: "Answers to: " + loraRow.info.trigger
                                        color: Theme.color.textMuted
                                        font.family: Theme.font.family
                                        font.pixelSize: Theme.font.small
                                    }
                                    Text {
                                        visible: !root.loraFits(loraRow.info.base)
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                        text: "Made for " + loraRow.info.base + ": on " + (root.model ? root.model.name : "this model")
                                              + " it may do nothing, or spoil the picture."
                                        color: Theme.color.warning
                                        font.family: Theme.font.family
                                        font.pixelSize: Theme.font.small
                                    }
                                }
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.size.gapSmall
                                AppButton {
                                    id: addLoraButton
                                    visible: loraLibrary.items.length > 0
                                    text: "Add a LoRA"
                                    glyph: Icons.add
                                    onClicked: { loraLibrary.refresh(); loraMenu.popup(addLoraButton, 0, addLoraButton.height) }
                                }
                                AppButton {
                                    variant: "subtle"
                                    text: "Open the LoRA folder"
                                    glyph: Icons.folder
                                    onClicked: loraLibrary.openFolder()
                                }
                            }
                            AppMenu {
                                id: loraMenu
                                Instantiator {
                                    model: loraLibrary.items
                                    delegate: AppMenuItem {
                                        required property var modelData
                                        text: modelData.name + (modelData.base ? "   (" + modelData.base + ")" : "")
                                        enabled: !root.loras.some((l) => l.name === modelData.name)
                                        onTriggered: root.addLora(modelData)
                                    }
                                    onObjectAdded: (i, o) => loraMenu.insertItem(i, o)
                                    onObjectRemoved: (i, o) => loraMenu.removeItem(o)
                                }
                            }
                        }

                        // Size
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.size.paddingLarge
                            Layout.rightMargin: Theme.size.paddingLarge
                            spacing: Theme.size.gap
                            SectionHeading { text: "Size" }
                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.size.gapSmall
                                Repeater {
                                    model: root.aspects
                                    delegate: AppButton {
                                        required property var modelData
                                        required property int index
                                        text: modelData.label
                                        variant: root.aspect === index ? "primary" : "normal"
                                        onClicked: root.aspect = index
                                    }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.size.gap
                                NumberField {
                                    Layout.fillWidth: true
                                    label: "Long side (pixels)"
                                    value: root.longSide; from: 256; to: 2048; stepSize: 64
                                    edited: root.longSide !== Math.max(root.defaults.width || 1024, root.defaults.height || 1024)
                                    onValueModified: (v) => root.longSide = v
                                }
                                Text {
                                    Layout.alignment: Qt.AlignBottom
                                    Layout.bottomMargin: Theme.size.gap
                                    text: root.imageWidth + " × " + root.imageHeight
                                    color: Theme.color.textMuted
                                    font.family: Theme.font.family
                                    font.pixelSize: Theme.font.body
                                }
                            }
                        }

                        // Quality
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.size.paddingLarge
                            Layout.rightMargin: Theme.size.paddingLarge
                            spacing: Theme.size.gap
                            RowLayout {
                                Layout.fillWidth: true
                                SectionHeading { text: "Settings"; Layout.fillWidth: true }
                                AppButton {
                                    variant: "subtle"
                                    text: "Model's defaults"
                                    glyph: Icons.reset
                                    tip: "Put steps, guidance and size back to what this model is made for"
                                    onClicked: root.useModelDefaults()
                                }
                            }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: Theme.size.gap
                                rowSpacing: Theme.size.gap
                                NumberField {
                                    Layout.fillWidth: true
                                    label: "Steps"
                                    tip: "More steps: more detail and slower. Turbo models are made for few steps."
                                    value: root.steps; from: 1; to: 100
                                    edited: root.steps !== (root.defaults["sample.steps"] || 20)
                                    onValueModified: (v) => root.steps = v
                                }
                                NumberField {
                                    Layout.fillWidth: true
                                    visible: root.ui.guidance === true
                                    label: "Guidance"
                                    tip: "How strictly it follows the prompt. Higher: closer to the words, less natural."
                                    value: root.guidance; from: 1; to: 15; stepSize: 0.5; decimals: 1
                                    edited: root.guidance !== (root.defaults["sample.guidance.txt_cfg"] || 1)
                                    onValueModified: (v) => root.guidance = v
                                }
                                NumberField {
                                    Layout.fillWidth: true
                                    visible: !root.isVideo
                                    label: "Pictures"
                                    tip: "How many to make, each with its own seed"
                                    value: root.count; from: 1; to: 8
                                    onValueModified: (v) => root.count = v
                                }
                                NumberField {
                                    Layout.fillWidth: true
                                    visible: root.isVideo
                                    label: "Length (seconds)"
                                    tip: "Longer takes longer: roughly a minute or more per second of video, and more graphics memory."
                                    value: root.seconds; from: 0.5; to: root.ui.maxSeconds || 5; stepSize: 0.5; decimals: 1
                                    onValueModified: (v) => root.seconds = v
                                }
                            }
                            Text {
                                text: "Seed"
                                color: Theme.color.textMuted
                                font.family: Theme.font.family
                                font.pixelSize: Theme.font.small
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.size.gapSmall
                                AppTextField {
                                    Layout.fillWidth: true
                                    text: root.seedText
                                    placeholderText: "Random"
                                    validator: RegularExpressionValidator { regularExpression: /\d{0,10}/ }
                                    onTextEdited: { root.seedText = text; root.lockSeed = text !== "" }
                                }
                                IconButton {
                                    glyph: root.lockSeed ? Icons.lock : Icons.unlock
                                    tip: root.lockSeed ? "Kept: every picture uses this seed. Click for a new one each time."
                                                       : "A new seed each time. Click to keep this one (to try small prompt changes on the same picture)."
                                    onClicked: root.lockSeed = !root.lockSeed && root.seedText !== ""
                                }
                                IconButton {
                                    glyph: Icons.dice
                                    tip: "A new random seed"
                                    onClicked: { root.seedText = ""; root.lockSeed = false }
                                }
                            }
                        }
                        Item { implicitHeight: Theme.size.gap }
                    }
                }

                // Generate
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: generateColumn.implicitHeight + 2 * Theme.size.padding
                    color: Theme.color.pane
                    Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: Theme.size.border; color: Theme.color.divider }
                    ColumnLayout {
                        id: generateColumn
                        anchors.fill: parent
                        anchors.margins: Theme.size.padding
                        anchors.leftMargin: Theme.size.paddingLarge
                        anchors.rightMargin: Theme.size.paddingLarge
                        spacing: Theme.size.gap
                        AppButton {
                            Layout.fillWidth: true
                            implicitHeight: Theme.size.generateHeight
                            variant: generator.busy ? "normal" : "primary"
                            enabled: root.model !== null
                            text: generator.busy ? "Stop" : root.isVideo ? "Generate video" : "Generate"
                            glyph: generator.busy ? Icons.stop : Icons.play
                            tip: generator.busy ? "Esc" : "Ctrl+Enter"
                            onClicked: generator.busy ? generator.cancel() : root.generate()
                        }
                        ProgressLine {
                            Layout.fillWidth: true
                            visible: generator.busy
                            value: generator.progress
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: generator.busy
                            text: generator.status
                            color: Theme.color.textMuted
                            font.family: Theme.font.family
                            font.pixelSize: Theme.font.small
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: Theme.size.border; color: Theme.color.divider }

        // ---- The picture ---------------------------------------------------
        ColumnLayout {
            id: picture
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            readonly property string current: root.shownImage !== "" ? root.shownImage
                                            : generator.sessionImages.length > 0 ? generator.sessionImages[0] : ""
            readonly property bool currentIsVideo: current.toLowerCase().endsWith(".mp4")

            Rectangle {
                id: canvas
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.color.canvas

                Image {
                    id: shown
                    anchors.fill: parent
                    anchors.margins: Theme.size.paddingLarge
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    smooth: true
                    mipmap: true
                    cache: false
                    visible: !playing.visible
                    source: generator.busy && generator.previewUrl !== "" ? generator.previewUrl
                          : picture.current !== "" && !picture.currentIsVideo ? "file:///" + picture.current : ""
                }
                VideoView {
                    id: playing
                    anchors.fill: parent
                    anchors.margins: Theme.size.paddingLarge
                    visible: !(generator.busy && generator.previewUrl !== "") && picture.currentIsVideo
                    source: picture.currentIsVideo ? picture.current : ""
                    playing: visible
                }
                Column {
                    visible: shown.source == "" && !playing.visible
                    anchors.centerIn: parent
                    spacing: Theme.size.gap
                    Glyph {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Icons.image
                        font.pixelSize: Theme.size.iconLarge * 2
                        color: Theme.color.textFaint
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: generator.busy ? generator.status : "Your pictures appear here."
                        color: Theme.color.textFaint
                        font.family: Theme.font.family
                        font.pixelSize: Theme.font.title
                    }
                }

                // What to do with the picture shown.
                Row {
                    visible: !generator.busy && picture.current !== ""
                    anchors { top: parent.top; right: parent.right; margins: Theme.size.padding }
                    spacing: Theme.size.gapSmall
                    AppButton {
                        visible: picture.currentIsVideo
                        text: "Open"
                        glyph: Icons.play
                        tip: "Play it in your video player, with sound"
                        onClicked: gallery.openExternally(picture.current)
                    }
                    AppButton {
                        visible: (root.canEdit || root.canStartFrom) && !picture.currentIsVideo
                        text: "Work from this"
                        glyph: Icons.add
                        tip: "Use this picture as a reference for the next one"
                        onClicked: root.addReference(picture.current)
                    }
                    UpscaleButton {
                        visible: !picture.currentIsVideo
                        path: picture.current
                        onStarted: root.shownImage = ""      // the bigger one shows when it's done
                    }
                    IconButton { visible: !picture.currentIsVideo; glyph: Icons.copy; tip: "Copy the picture"; onClicked: gallery.copyImage(picture.current) }
                    IconButton { glyph: Icons.folder; tip: "Show in its folder"; onClicked: gallery.reveal(picture.current) }
                }
            }

            // This session's pictures.
            Rectangle {
                visible: generator.sessionImages.length > 1
                Layout.fillWidth: true
                implicitHeight: Theme.size.thumbSize + 2 * Theme.size.gap
                color: Theme.color.pane
                ListView {
                    anchors.fill: parent
                    anchors.margins: Theme.size.gap
                    orientation: ListView.Horizontal
                    spacing: Theme.size.gap
                    clip: true
                    model: generator.sessionImages
                    delegate: Rectangle {
                        id: tile
                        required property string modelData
                        width: Theme.size.thumbSize; height: width
                        radius: Theme.size.radiusSmall
                        color: Theme.color.raised
                        border.width: Theme.size.focusWidth
                        border.color: (root.shownImage === "" ? generator.sessionImages[0] : root.shownImage) === modelData
                                      ? Theme.color.accent : "transparent"
                        Image {
                            anchors.fill: parent
                            anchors.margins: Theme.size.focusWidth
                            source: tile.modelData.toLowerCase().endsWith(".mp4")
                                    ? "image://videoposter/" + encodeURIComponent(tile.modelData)
                                    : "file:///" + tile.modelData
                            sourceSize.width: Theme.size.thumbSize * 2
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                        MouseArea { anchors.fill: parent; onClicked: root.shownImage = tile.modelData }
                    }
                }
            }
        }
    }
}
