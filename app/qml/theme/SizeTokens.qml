import QtQuick

// Spacing, sizes and corner radii. Defaults suit any theme; a theme may
// override them (a compact theme, say).
QtObject {
    property int radiusSmall: 4
    property int radius: 6
    property int radiusLarge: 10

    property int gapSmall: 4
    property int gap: 8
    property int gapLarge: 16
    property int padding: 12
    property int paddingLarge: 20

    property int border: 1
    property int focusWidth: 2
    property int markerWidth: 3          // the bar under the current page's tab

    property int toolbarHeight: 52
    property int checkSize: 16
    property int statusHeight: 30
    property int buttonHeight: 32
    property int generateHeight: 44      // the Generate button
    property int fieldHeight: 34
    property int tagHeight: 20
    property int icon: 16
    property int iconSmall: 12
    property int iconLarge: 32
    property int scrollBar: 6
    property int progressHeight: 4

    property int controlsWidth: 380      // the Create page's settings column
    property int detailsWidth: 380       // the Gallery's details column
    property int thumbSize: 72           // this session's pictures, under the big one
    property int tileSize: 196           // the Gallery's tiles
    property int refThumb: 64            // a reference image
    property int promptHeight: 120
    property int contentMaxWidth: 920    // Models and Settings stop growing past this
    property int dialogWidth: 440
    property int menuWidth: 220
}
