import QtQuick
import Quilt.Controls
import "../controls"

// What floats in the air: which kind, how it is lit, how it moves and how deep the air is.
//
// A NodeInspector with a layer's sections and not a LayerInspector, which would have them first.
// Particles nearly always fill the canvas, and whoever adds some wants to pick a kind.
NodeInspector {
    id: root

    readonly property bool flies: root.node?.motion === "flight"
    /// A star stands upright and a petal turns as it likes: neither is drawn out along its way.
    readonly property bool stretches: root.node?.shape !== "star" && root.node?.shape !== "petal"

    Section {
        title: qsTr("Particles")
        key: "particles.kind"

        ParticleStyles { node: root.node }

        ChoiceRow {
            node: root.node; name: "shape"
            label: qsTr("Shape")
            info: qsTr("A soft light, a flat disc like a lamp out of focus, a star with four rays, or "
                       + "the petal of a cherry blossom.")
            options: [
                { text: qsTr("Glow"), value: "glow" },
                { text: qsTr("Disc"), value: "disc" },
                { text: qsTr("Star"), value: "star" },
                { text: qsTr("Petal"), value: "petal" }
            ]
        }
        NumberRow {
            node: root.node; name: "count"
            label: qsTr("Number")
            info: qsTr("How many there are. A few large ones often do more than many small ones.")
            details: qsTr("Hundreds cost next to nothing: only the pixels they cover are drawn. What "
                          + "does cost is a Blur node after this one, which needs textures as large as "
                          + "the canvas. Out of focus, below, looks the same and needs none.")
            from: 0; to: 1000; step: 1; integer: true
            minimum: 0; maximum: 10000
        }
        NumberRow {
            node: root.node; name: "size"
            label: qsTr("Size")
            info: qsTr("How wide one is that is neither near nor far, as a fraction of canvas height.")
            from: 0; to: 0.1; step: 0.0005; decimals: 4
            minimum: 0
        }
        NumberRow {
            node: root.node; name: "sizeVariation"
            label: qsTr("Size variation")
            info: qsTr("How unlike each other they are. At 0 only the depth makes a difference.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.stretches
            node: root.node; name: "stretch"
            label: qsTr("Stretch")
            info: qsTr("Draws them out along the way they go: 0 is round, 1 a spark, 15 is rain.")
            from: 0; to: 20; step: 0.1
            minimum: 0
        }
        NumberRow {
            node: root.node; name: "seed"
            label: qsTr("Pattern")
            info: qsTr("Which random arrangement. Give a second Particles node another number, or the "
                       + "two lie on top of each other.")
            from: 0; to: 99; step: 1; integer: true
        }
    }

    Section {
        title: qsTr("Light")
        key: "particles.light"

        ColorRow {
            node: root.node; name: "colorA"
            label: qsTr("Colour A")
            info: qsTr("Each particle has a colour of its own, somewhere between A and B.")
        }
        ColorRow {
            node: root.node; name: "colorB"
            label: qsTr("Colour B")
            info: qsTr("The other end of the range of colours. The same as A has them all alike.")
        }
        NumberRow {
            node: root.node; name: "brightness"
            label: qsTr("Brightness")
            info: qsTr("Above 1 their middles burn out to white, as a light does on film.")
            details: qsTr("Link this to a separator to have them flare up on a hit. Opacity, further "
                          + "down, only ever makes them fainter.")
            from: 0; to: 5; step: 0.05
            minimum: 0
        }
        NumberRow {
            node: root.node; name: "twinkle"
            label: qsTr("Twinkle")
            info: qsTr("How dark each goes in between, at a time of its own. At 1 it goes out, like a "
                       + "firefly.")
            from: 0; to: 1
        }
        NumberRow {
            node: root.node; name: "twinkleSpeed"
            label: qsTr("Twinkle speed")
            info: qsTr("Times a second.")
            from: 0; to: 4; step: 0.01
        }
    }

    Section {
        title: qsTr("Movement")
        key: "particles.movement"

        ChoiceRow {
            node: root.node; name: "motion"
            label: qsTr("Movement")
            info: qsTr("Across the picture, or out of its middle and past whoever is watching.")
            options: [
                { text: qsTr("Drift"), value: "drift" },
                { text: qsTr("Flight"), value: "flight" }
            ]
        }
        NumberRow {
            node: root.node; name: "speed"
            label: qsTr("Speed")
            info: root.flies ? qsTr("How many times a second one gets from the far end to here.")
                             : qsTr("Canvas heights a second. 0.03 hangs in the air, 1 is rain.")
            details: qsTr("This cannot be linked to audio, and neither can the direction or the depth. "
                          + "Where a particle is, is its speed times all the time there has been, so "
                          + "two minutes in, a little more speed would throw it across the screen.\n\n"
                          + "To have them jump on a beat, link Push.")
            from: 0; to: 1.5; step: 0.005
        }
        NumberRow {
            visible: !root.flies
            node: root.node; name: "direction"
            label: qsTr("Direction")
            info: qsTr("0 is up, 90 to the right, 180 down.")
            from: 0; to: 360; step: 1; unit: "°"
        }
        NumberRow {
            visible: !root.flies
            node: root.node; name: "spread"
            label: qsTr("Spread")
            info: qsTr("How far apart their directions are. 360 is every way at once.")
            from: 0; to: 360; step: 1; unit: "°"
        }
        NumberRow {
            node: root.node; name: "sway"
            label: qsTr("Sway")
            info: qsTr("How far each strays from its straight line, as a fraction of canvas height.")
            from: 0; to: 0.3; step: 0.005
        }
        NumberRow {
            node: root.node; name: "swaySpeed"
            label: qsTr("Sway speed")
            info: qsTr("Times a second, to and fro. Petals turn over by it as well.")
            from: 0; to: 2; step: 0.01
        }
        NumberRow {
            node: root.node; name: "push"
            label: qsTr("Push")
            info: qsTr("Out from the middle, the near ones furthest, as if the camera moved in. Link "
                       + "this to a kick.")
            from: 0; to: 1; step: 0.01
            minimum: 0
        }
    }

    Section {
        title: qsTr("Depth")
        key: "particles.depth"

        NumberRow {
            visible: !root.flies
            node: root.node; name: "depth"
            label: qsTr("Depth")
            info: qsTr("How much larger and faster the near ones are than the far ones. At 0 they are "
                       + "all as far away.")
            from: 0; to: 1
        }
        NumberRow {
            node: root.node; name: "defocus"
            label: qsTr("Out of focus")
            info: qsTr("How large and soft those get that are not in focus, as a fraction of canvas "
                       + "height.")
            from: 0; to: 0.3; step: 0.001
            minimum: 0
        }
        NumberRow {
            node: root.node; name: "focus"
            label: qsTr("Focus")
            info: qsTr("What is sharp: 0 is the furthest, 1 the nearest.")
            from: 0; to: 1
        }
        NumberRow {
            node: root.node; name: "edgeFade"
            label: qsTr("Edge fade")
            info: qsTr("How much of the box, from each side, they fade in and out over. For particles "
                       + "in only a part of the picture.")
            from: 0; to: 0.5
            minimum: 0
        }
    }

    LayerSection { node: root.node }
    PlacementSection { node: root.node }
    WiggleSection { node: root.node }
}
