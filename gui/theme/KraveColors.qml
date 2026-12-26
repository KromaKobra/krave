import QtQuick
import Quilt.Style

// Quilt's palette roles, and the few colours only Krave has a use for.
//
// The extra ones are for things no UI kit knows about: the ground the canvas sits on, and
// the three kinds of wire in the graph.
Colors {
    /// The letterbox around the canvas, and the ground of the graph. Darker than any
    /// panel, so the picture is never the darkest thing on screen by accident.
    property color stage: canvas
    /// An edge that has to be noticed: a hovered field, a hovered node, a dialog.
    property color borderStrong: border

    /// Under the picture on a card: somewhere between black and white, so that neither of them
    /// is lost on it.
    property color checkerLight: "#5b5f76"
    property color checkerDark: "#4c5065"

    // On the canvas, over a picture that can be any colour at all.
    /// What is not being pointed at is this much darker.
    property color veil: "#cc000000"
    /// The line round what is selected, and what sets it off from something as light.
    property color outline: "#d9d1ff"
    property color outlineShade: "#99000000"

    // Connection types are colour-coded and the colour IS the type: a port, an edge and
    // a rubber band for the same kind of data are the same hue.
    //
    // `accent` is a near neighbour of portVisual, which is why the graph never uses an
    // accent FILL -- selection is an accent ring.
    property color portVisual: accent   // screen data
    property color portAudio: warning   // audio data
    property color portMask: driven     // reserved, input-only

    /// The one switch on a kind string in the whole QML tree.
    function portColor(kind) {
        return kind === "audio" ? portAudio : kind === "mask" ? portMask : portVisual
    }
}
