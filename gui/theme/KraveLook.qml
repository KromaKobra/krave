pragma ComponentBehavior: Bound

import QtQuick
import Quilt.Style
import Quilt.Themes.Quilt

import krave

// How Krave's parts are drawn: Quilt's own look, with two changes to it and a handful of
// parts Quilt has no name for.
//
// Building on QuiltLook rather than writing a Look out in full is deliberate. A full one is
// some forty part styles that would have to be kept in step with Quilt's by hand; this way
// a part Krave says nothing about keeps looking the way Quilt means it to.
//
// `look.tokens` is KraveColors; `look.palette` is the roles every Quilt theme has.
QuiltLook {
    id: look

    // ------------------------------------------------------- changes to Quilt's

    // Fields are wells with an outline, and hovering one firms up the outline rather than
    // lightening the well. The panels here are dark enough that a lighter well reads as
    // selected.
    field: PartStyle {
        rest { fill: look.palette.control; border: look.palette.controlBorder; borderWidth: 1 }
        flat { fill: "transparent"; borderWidth: 0 }
        hovered.border: look.tokens.borderStrong
        disabled.ink: look.palette.textTertiary
    }

    // The level in a ranged number field IS the slider, so it takes the accent. As a
    // tint, not a flood: a separator has over twenty of these in one column.
    fieldLevel: PartStyle {
        rest.fill: look.alpha(look.palette.accent, 0.30)
        hovered.fill: look.alpha(look.palette.accent, 0.38)
        pressed.fill: look.alpha(look.palette.accent, 0.52)
    }

    // ------------------------------------------------------------- Krave's own

    // The one button that is a shape of its own: play and pause.
    PartStyle {
        name: "playButton"
        radius: 999
        rest { fill: "transparent"; border: look.palette.accent; borderWidth: 1.5; ink: look.palette.accent }
        hovered.fill: look.alpha(look.palette.accent, 0.12)
        pressed.fill: look.alpha(look.palette.accent, 0.22)
        disabled { border: look.tokens.borderStrong; ink: look.palette.textTertiary }
    }

    // A button that is one of several to pick from, and says which one it is now.
    PartStyle {
        name: "choice"
        base: look.button
        checked { fill: look.alpha(look.palette.accent, 0.24); border: look.palette.accent; ink: look.tokens.text }
    }

    PartStyle {
        name: "dialog"
        radius: 14
        rest { fill: look.palette.surface; border: look.tokens.borderStrong; borderWidth: 1 }
    }

    // The strip under the title bar that says what could not be reopened.
    PartStyle {
        name: "notice"
        radius: 0
        rest { fill: look.alpha(look.palette.warning, 0.10); ink: look.palette.warning }
    }

    // A node in the graph. `marked` is the Output node at rest, which gets a stronger edge
    // because it is the root of the render. Selected is not here: that ring is the same
    // thickness at any zoom, which only the card knows (NodeCard).
    PartStyle {
        name: "nodeCard"
        radius: 7
        rest { fill: look.palette.surface; border: look.palette.border; borderWidth: 1 }
        hovered.border: look.tokens.borderStrong
        marked.border: look.alpha(look.palette.text, 0.22)
    }

    // Small pills of read-only text: the canvas size, the frame rate, a node's type.
    PartStyle {
        name: "tag"
        radius: 6
        rest { fill: look.alpha(look.palette.text, 0.07); ink: look.palette.textSecondary }
        checked { fill: look.alpha(look.palette.accent, 0.24); ink: look.tokens.text }
    }

    // ------------------------------------------------------------- text styles

    // Times and counts, where digits changing must not make the text wobble.
    TextStyle { name: "mono"; family: Fonts.mono }
    TextStyle { name: "monoSmall"; family: Fonts.mono; size: 10; color: look.palette.textTertiary }
    TextStyle { name: "heading"; size: 15; weight: Font.Medium }
    TextStyle { name: "hint"; size: 11; color: look.palette.textTertiary }
}
