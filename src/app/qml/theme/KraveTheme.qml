import QtQuick
import Quilt.Style

import krave
import "Glyphs.js" as Glyphs

// Nocturne: the single source of visual truth for the editor.
//
// Every colour, size and font in the editor comes from here, by way of Quilt, whose
// controls all read the theme they sit in. Nothing downstream hard-codes a hex, so
// retuning the app is a matter of editing this file.
//
// The palette is a dark, near-neutral blue-grey ground with one blurple accent used as a
// line and a glow rather than a flood. Dark only: the picture being edited is almost
// always dark, and a light surround changes how it is judged.
//
// NOT the canvas. What a project looks like is its own business; VisualizerCanvas and
// everything in layers/ must never read a theme, because the exporter draws them with no
// editor around them.
ThemeSpec {
    name: "Nocturne"

    // Written inline rather than declared elsewhere and referred to by id: a palette
    // that is a reference can be gone before the theme that holds it.
    dark: KraveColors {
        dark: true

        // Grounds, furthest to nearest.
        stage: "#0d0e17"
        canvas: "#161826"
        well: "#1b1d2b"
        surface: "#232532"
        raised: "#292b3a"

        control: "#1b1d2b"
        controlHover: "#313445"
        controlFill: "#3c3f52"
        controlBorder: Qt.rgba(0.914, 0.914, 0.929, 0.14)
        border: Qt.rgba(0.914, 0.914, 0.929, 0.13)
        borderStrong: Qt.rgba(0.914, 0.914, 0.929, 0.28)
        shadow: Qt.rgba(0, 0, 0, 0.35)
        scrim: Qt.rgba(0, 0, 0, 0.6)

        text: "#e9e9ed"
        textSecondary: "#b1b1b8"
        textTertiary: "#868791"

        accent: "#9184d9"
        accentInk: "#161826"

        // Status hues. Kept low-chroma so they read as information, not decoration.
        driven: "#6fb6ef"
        error: "#e0899a"
        danger: "#e0899a"
        dangerInk: "#161826"
        warning: "#d9b184"
        success: "#8fc9a3"

        portVisual: "#b07cff"
        portAudio: "#e8a05c"
        portMask: "#6fb6ef"
    }

    type {
        fontFamily: Fonts.sans
        fontSize: 12
        fontSizeSmall: 11
        iconGrid: 24
        iconStrokeWidth: 1.1
        icons: Glyphs.all
    }

    // Dense on purpose: this is a control surface, not a document.
    metrics {
        gap: 0              // panels sit flush, parted by a hairline
        windowRadius: 10
        controlHeight: 26
        rowHeight: 30
        glyphSize: 13
        radius: 8
    }

    look: Component { KraveLook { } }
}
