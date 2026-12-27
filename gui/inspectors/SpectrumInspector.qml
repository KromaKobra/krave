import QtQuick
import Quilt.Controls

// Shape and colour controls for a spectrum node.
LayerInspector {
    id: root

    // sourceId() is a call, which a binding cannot follow. Reading `connections` first is
    // what makes this one run again when the graph is rewired.
    readonly property bool wired: {
        const edges = nodeGraph.connections
        return edges.length > 0 && root.node !== null && root.node.sourceId("audio") !== 0
    }

    readonly property bool canTaper: root.node?.orientation !== "radial" && root.node?.arc !== 0
                                     && root.node?.shape === "bars"
    /// The bars match the arc, and there is one.
    readonly property bool tapered: root.canTaper && root.node?.barsMatchArc === true

    Section {
        title: qsTr("Shape")
        key: "spectrum.shape"

        InspectorNote {
            text: root.node?.mirrorSpectrum === true
                  ? qsTr("%1 bars — the separator's bands, reflected").arg(root.node.barCount)
                  : qsTr("%1 bars, set by the separator's band count")
                      .arg(root.node ? root.node.barCount : 0)
        }
        ChoiceRow {
            node: root.node; name: "shape"
            label: qsTr("Draw as")
            info: qsTr("Separate bars, one smooth outline through the tops of them, or "
                       + "round bars that flow up out of the ground.")
            options: [
                { text: qsTr("Bars"), value: "bars" },
                { text: qsTr("Curve"), value: "curve" },
                { text: qsTr("Fluid"), value: "fluid" }
            ]
        }
        ChoiceRow {
            node: root.node; name: "orientation"
            label: qsTr("Orientation")
            info: qsTr("Whether the bars stand along a line or radiate out from a "
                       + "ring in the middle.")
            options: [
                { text: qsTr("Linear"), value: "linear" },
                { text: qsTr("Radial"), value: "radial" }
            ]
        }
        CheckRow {
            node: root.node; name: "mirrorBars"
            label: qsTr("Mirror bars")
            info: qsTr("Each bar grows both ways from its base line instead of "
                       + "only into the node's box.")
            details: qsTr("This is a vertical mirror, and it works in either "
                          + "orientation: linear bars grow up and down from the "
                          + "centre line, radial bars grow outward and inward from "
                          + "the inner ring.\n\n"
                          + "It is not the same thing as Mirror spectrum, which "
                          + "reflects the frequency axis instead. The two are "
                          + "independent and are often used together.")
        }
        NumberRow {
            visible: root.node?.orientation === "radial"
            node: root.node; name: "innerRadius"
            label: qsTr("Inner radius")
            info: qsTr("Radial only: how big the hole in the middle is, as a "
                       + "fraction of the node's shorter side.")
            from: 0.05; to: 0.9
        }
        NumberRow {
            visible: root.node?.orientation !== "radial"
            node: root.node; name: "arc"
            label: qsTr("Arc")
            info: qsTr("Bends the base line. 0 is straight, positive bows it up "
                       + "into a dome, negative down into a bowl.")
            details: qsTr("The bars keep their order along the line; only the line "
                          + "itself curves. The arc spans |value| × 180 degrees, so "
                          + "0.5 is a quarter turn and 1 bends the row into a "
                          + "complete half circle.\n\n"
                          + "Wide arcs leave wedge-shaped gaps between bars, "
                          + "because each bar keeps a constant width while its slot "
                          + "widens with radius. Bars match arc fixes that.")
            from: -1; to: 1
        }
        CheckRow {
            visible: root.canTaper
            node: root.node; name: "barsMatchArc"
            label: qsTr("Bars match arc")
            info: qsTr("Bars taper to fill their slot at every radius, closing the "
                       + "wedge gaps.")
        }
        CheckRow {
            visible: root.tapered
            node: root.node; name: "roundCorners"
            label: qsTr("Round corners")
            info: qsTr("Rounds the tops of the bars, and the inside corners where a bar "
                       + "touches a shorter one. Corner radius sets how much.")
        }
        NumberRow {
            visible: root.node?.shape !== "curve"
            node: root.node; name: "barWidthRatio"
            label: qsTr("Bar width")
            info: qsTr("How much of its slot each bar fills. Lower leaves wider "
                       + "gaps between them.")
            from: 0.05; to: 1
        }
        NumberRow {
            visible: root.node?.shape === "fluid"
            node: root.node; name: "melt"
            label: qsTr("Melt")
            info: qsTr("How far the ground rises with the bars, so they grow out of a "
                       + "swell. 0 keeps it flat.")
            from: 0; to: 1
        }
        NumberRow {
            // Without Round corners a bar that matches the arc has none, and this does nothing.
            visible: root.node?.shape === "bars"
                     && (!root.tapered || root.node?.roundCorners === true)
            node: root.node; name: "cornerRadius"
            label: qsTr("Corner radius")
            info: qsTr("Rounds the ends of every bar.")
            from: 0; to: 24; step: 0.5; unit: "px"
        }
        NumberRow {
            node: root.node; name: "minHeight"
            label: qsTr("Min height")
            info: qsTr("The height a bar keeps when its band is silent, so the row "
                       + "never disappears completely.")
            from: 0; to: 0.5; step: 0.001
        }
        NumberRow {
            node: root.node; name: "maxHeight"
            label: qsTr("Max height")
            info: qsTr("How tall a bar at full level reaches, as a fraction of the "
                       + "node's height.")
            from: 0.05; to: 1
        }
        CheckRow {
            node: root.node; name: "mirrorSpectrum"
            label: qsTr("Mirror spectrum")
            info: qsTr("Repeats the band order back on itself, so the spectrum "
                       + "reads symmetrically.")
            details: qsTr("This reflects the frequency axis, not the bars: the "
                          + "same bands appear twice, once in each direction. It is "
                          + "what gives the symmetric skyline look, and it doubles "
                          + "the number of bars drawn.\n\n"
                          + "Independent of both Orientation and Mirror bars — on a "
                          + "radial node it makes the ring symmetric about its "
                          + "vertical axis.")
        }
        CheckRow {
            visible: root.node?.mirrorSpectrum === true
            node: root.node; name: "bassInner"
            label: qsTr("Bass in the centre")
            info: qsTr("Which end of the mirrored spectrum meets in the middle. "
                       + "Off puts the lowest bands at both outer edges instead.")
        }
        CheckRow {
            visible: root.node?.mirrorSpectrum === true
            node: root.node; name: "singleCentreBar"
            label: qsTr("Single centre bar")
            info: qsTr("Draws the band in the middle once, as wide as any other bar.")
            details: qsTr("Off, each half brings its own. The two are always the same "
                          + "height, so where bars touch they look like one bar twice as "
                          + "wide.\n\n"
                          + "On a radial node this goes for the top of the ring as well as "
                          + "the bottom.")
        }
    }

    Section {
        title: qsTr("Colour")
        key: "spectrum.colour"

        ChoiceRow {
            node: root.node; name: "colorMode"
            label: qsTr("Mode")
            info: qsTr("Solid paints every bar Colour A; Gradient blends A into B "
                       + "across the row; Spectrum sweeps a hue across it.")
            options: [
                { text: qsTr("Solid"), value: "solid" },
                { text: qsTr("Gradient"), value: "gradient" },
                { text: qsTr("Spectrum"), value: "spectrum" }
            ]
        }
        ColorRow {
            visible: root.node?.colorMode !== "spectrum"
            node: root.node; name: "colorA"
            label: qsTr("Colour A")
            info: qsTr("The bar colour, or the low-frequency end of the gradient.")
        }
        ColorRow {
            visible: root.node?.colorMode === "gradient"
            node: root.node; name: "colorB"
            label: qsTr("Colour B")
            info: qsTr("The high-frequency end of the gradient.")
        }
        NumberRow {
            node: root.node; name: "reactiveBrightness"
            label: qsTr("Reactive brightness")
            info: qsTr("Extra brightness given to each bar in proportion to its "
                       + "level. At 0 the colour ignores the audio entirely.")
            from: 0; to: 2
        }
        InspectorNote {
            text: root.wired
                  ? qsTr("Frequency response, smoothing and dynamics live on the separator "
                         + "that feeds this one.")
                  : qsTr("Nothing is wired to this node's audio input, so it has no bands "
                         + "to draw. Connect a separator to it in the graph.")
        }
    }
}
