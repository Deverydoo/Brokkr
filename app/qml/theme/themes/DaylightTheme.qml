import QtQuick

// Daylight: light greys, the same ember accent, darkened to read on white.
ThemeSpec {
    name: "Daylight"
    dark: false

    color: ColorTokens {
        window: "#f3f1ef"
        pane: "#faf9f8"
        canvas: "#e6e3e0"
        raised: "#ffffff"
        overlay: "#ffffff"
        hover: "#ebe8e5"
        pressed: "#e0dcd8"
        selection: "#fde3cf"
        divider: "#e3dfdb"
        border: "#d4cfca"
        borderStrong: "#b8b1aa"
        focus: "#d0601a"
        scrim: "#59000000"
        dropTint: "#26d0601a"

        text: "#1e1a17"
        textMuted: "#5f5852"
        textFaint: "#8f8780"
        placeholder: "#a39b94"
        textOnAccent: "#ffffff"

        accent: "#d0601a"
        accentHover: "#dc6e28"
        accentPressed: "#b85212"
        accentSoft: "#26d0601a"

        edited: "#a86d00"
        editedSoft: "#1fa86d00"
        danger: "#c4303c"
        dangerSoft: "#1fc4303c"
        success: "#1f8a50"
        successSoft: "#1f1f8a50"
        warning: "#a86d00"
        warningSoft: "#1fa86d00"

        abilityText: "#2f6fd6"
        abilityEdit: "#8a4fc4"
        abilityVideo: "#1a8fb5"
        abilityUpscale: "#b8456a"
    }
}
