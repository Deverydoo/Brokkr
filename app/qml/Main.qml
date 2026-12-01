import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Brokkr

ApplicationWindow {
    id: window
    width: 1440
    height: 900
    minimumWidth: 1000
    minimumHeight: 640
    visible: true
    title: "Brokkr"
    color: Theme.color.window

    // The Settings page picks the theme; everything else follows Theme.
    Binding { target: Theme; property: "name"; value: settings.theme }

    property int page: 0      // 0 Create, 1 Gallery, 2 Models, 3 Settings

    header: TopBar {
        page: window.page
        onPageRequested: (p) => window.page = p
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: window.page

        CreateView {
            id: create
            onGetModels: window.page = 2
        }
        GalleryView {
            onReuse: (info) => { create.apply(info); window.page = 0 }
            onUseAsReference: (path) => { create.addReference(path); window.page = 0 }
        }
        ModelsView {}
        SettingsView {}
    }

    Toast { id: toast }
    Connections {
        target: generator
        function onMessage(text) { toast.show(text) }
    }
    Connections {
        target: catalog
        function onMessage(text) { toast.show(text) }
    }

    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        onActivated: { window.page = 0; create.generate() }
    }
    Shortcut {
        sequence: "Escape"
        enabled: generator.busy
        onActivated: generator.cancel()
    }
}
