pragma Singleton
import QtQuick

// Icon glyphs, from the icon font named in Theme.font.iconFamily
// (Segoe MDL2 Assets, part of Windows 10 and 11).
QtObject {
    readonly property string add: ""
    readonly property string close: ""
    readonly property string remove: ""
    readonly property string check: ""
    readonly property string folder: ""
    readonly property string info: ""
    readonly property string warning: ""
    readonly property string error: ""
    readonly property string download: ""
    readonly property string chevronDown: ""
    readonly property string create: ""        // a brush: the Create page
    readonly property string gallery: ""       // pictures
    readonly property string models: ""        // a box
    readonly property string settings: ""
    readonly property string dice: ""          // a new random seed
    readonly property string lock: ""
    readonly property string unlock: ""
    readonly property string stop: ""
    readonly property string play: ""
    readonly property string copy: ""
    readonly property string reuse: ""         // use these settings again
    readonly property string image: ""
    readonly property string link: ""
    readonly property string reset: ""
    readonly property string upscale: ""      // arrows outward: bigger
}
