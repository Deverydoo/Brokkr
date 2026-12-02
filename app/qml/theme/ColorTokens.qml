import QtQuick

// Every colour the app uses. A theme fills these in; nothing outside the
// theme folder names a colour, so a new theme is one new file.
QtObject {
    // Surfaces, back to front
    property color window          // behind everything
    property color pane            // side panels
    property color canvas          // behind the picture being shown
    property color raised          // inputs, cards
    property color overlay         // menus, dialogs, tooltips
    property color hover
    property color pressed
    property color selection       // the selected tile or row
    property color divider         // hairlines between areas
    property color border          // around inputs and buttons
    property color borderStrong    // hovered borders
    property color focus           // keyboard focus ring
    property color scrim           // behind a dialog
    property color dropTint        // over an area while files are dragged in

    // Text
    property color text
    property color textMuted
    property color textFaint
    property color placeholder
    property color textOnAccent

    // The accent: the main button, progress, selection marks, links
    property color accent
    property color accentHover
    property color accentPressed
    property color accentSoft

    // Meaning
    property color edited          // a value changed from the model's default
    property color editedSoft
    property color danger
    property color dangerSoft
    property color success
    property color successSoft
    property color warning
    property color warningSoft

    // Model tags
    property color abilityText     // makes images from a prompt
    property color abilityEdit     // edits pictures
    property color abilityVideo
    property color abilityUpscale  // makes pictures bigger
}
