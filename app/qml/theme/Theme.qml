pragma Singleton
import QtQuick

// The theme in use. Components read Theme.color.*, Theme.size.* and
// Theme.font.* and nothing else, so switching `name` restyles everything.
// Main.qml binds `name` to the Settings page's choice.
//
// Adding a theme: copy themes/ForgeTheme.qml, change the values, list it in
// `available` below (and in app/CMakeLists.txt).
QtObject {
    readonly property list<ThemeSpec> available: [
        ForgeTheme {},
        DaylightTheme {}
    ]

    property string name: "Forge"

    readonly property ThemeSpec current: {
        for (let i = 0; i < available.length; ++i)
            if (available[i].name === name) return available[i]
        return available[0]
    }

    readonly property ColorTokens color: current.color
    readonly property SizeTokens size: current.size
    readonly property FontTokens font: current.font
}
