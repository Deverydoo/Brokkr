import QtQuick

// Forge: dark, warm greys, an ember accent. The default.
// (Colours with transparency are written #AARRGGBB.)
ThemeSpec {
    name: "Forge"
    dark: true

    color: ColorTokens {
        window: "#121110"
        pane: "#181615"
        canvas: "#0c0b0a"
        raised: "#201d1b"
        overlay: "#272321"
        hover: "#26221f"
        pressed: "#2f2a26"
        selection: "#3a2a1f"
        divider: "#272321"
        border: "#332e2a"
        borderStrong: "#463f39"
        focus: "#ff9a4d"
        scrim: "#8c000000"
        dropTint: "#26ff8a3d"

        text: "#efeae6"
        textMuted: "#aaa29b"
        textFaint: "#756d66"
        placeholder: "#655e58"
        textOnAccent: "#1a0f08"

        accent: "#ff8a3d"
        accentHover: "#ff9a55"
        accentPressed: "#e8772c"
        accentSoft: "#2bff8a3d"

        edited: "#e6b35c"
        editedSoft: "#24e6b35c"
        danger: "#f0717a"
        dangerSoft: "#24f0717a"
        success: "#62cf91"
        successSoft: "#2462cf91"
        warning: "#e6b35c"
        warningSoft: "#24e6b35c"

        abilityText: "#7fb2ff"
        abilityEdit: "#c79bf2"
        abilityVideo: "#56c2e8"
        abilityUpscale: "#e8a0b4"
    }
}
