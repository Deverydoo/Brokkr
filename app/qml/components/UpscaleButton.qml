import QtQuick
import QtQuick.Controls.Basic
import Brokkr

// "Upscale" for one picture. With one upscaler installed it starts at once;
// with several it asks which; with none, the Generator says to get one.
AppButton {
    id: button
    property string path: ""
    signal started()

    readonly property var upscalers: catalog.upscalers
    text: "Upscale"
    glyph: Icons.upscale
    enabled: !generator.busy && path !== ""
    tip: upscalers.length === 0 ? "Make it " + settings.upscaleBy + "× bigger and sharper (get an upscaler on the Models page first)"
                                : "Make it " + settings.upscaleBy + "× bigger and sharper (2× or 4× is set in Settings)"

    function run(id) { if (generator.upscale(button.path, id)) button.started() }
    onClicked: {
        if (upscalers.length > 1) menu.popup(button, 0, button.height)
        else run(upscalers.length === 1 ? upscalers[0].id : "")
    }

    AppMenu {
        id: menu
        Instantiator {
            model: button.upscalers
            delegate: AppMenuItem {
                required property var modelData
                text: modelData.name
                onTriggered: button.run(modelData.id)
            }
            onObjectAdded: (i, o) => menu.insertItem(i, o)
            onObjectRemoved: (i, o) => menu.removeItem(o)
        }
    }
}
