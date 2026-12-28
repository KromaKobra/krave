import QtQuick
import Quilt.Controls

// The three effects a blur node carries, and the circle that limits them.
//
// Not a LayerInspector: a blur has no box of its own, so no placement applies to it.
NodeInspector {
    id: root

    Section {
        title: qsTr("Blur")
        key: "blur.blur"

        SwitchRow {
            node: root.node; name: "gaussianEnabled"
            label: qsTr("Gaussian")
            info: qsTr("Softens everything feeding this node.")
            details: qsTr("Each layer upstream is blurred on its OWN, not as a "
                          + "composited group. Where two upstream layers overlap "
                          + "that is not the same picture — you get the blur of "
                          + "each, stacked, rather than the blur of the pair. A "
                          + "flat Background upstream also stays looking sharp, "
                          + "because blurring a solid colour returns the same "
                          + "solid colour.\n\n"
                          + "To smear two layers together, put a blur on each arm "
                          + "before the Merge rather than one after it.")
        }
        NumberRow {
            visible: root.node?.gaussianEnabled === true
            node: root.node; name: "gaussianAmount"
            label: qsTr("Radius")
            info: qsTr("How far the blur reaches, as a fraction of the canvas "
                       + "height.")
            details: qsTr("A fraction rather than a pixel count, so the exported "
                          + "frame matches the preview: the same project blurred "
                          + "by 0.02 covers the same share of the picture at "
                          + "640×360 and at 4K.")
            from: 0; to: 0.2; step: 0.001
        }
        SwitchRow {
            node: root.node; name: "chromaBlurEnabled"
            label: qsTr("Chroma blur")
            info: qsTr("Blurs the colour but not the brightness, so edges stay "
                       + "crisp while the colour bleeds across them.")
            details: qsTr("The picture is split into brightness and two colour "
                          + "axes; only the colour axes are softened. It is what "
                          + "cheap video compression does, and at a large radius "
                          + "it reads as colour smeared loose from the shapes "
                          + "carrying it.\n\n"
                          + "Independent of Gaussian: with Gaussian off the "
                          + "brightness stays completely sharp.")
        }
        NumberRow {
            visible: root.node?.chromaBlurEnabled === true
            node: root.node; name: "chromaBlurAmount"
            label: qsTr("Chroma radius")
            info: qsTr("How far the colour bleeds, as a fraction of the canvas "
                       + "height. Usually worth more than the Gaussian radius.")
            from: 0; to: 0.3; step: 0.001
        }
    }

    Section {
        title: qsTr("Separation")
        key: "blur.separation"

        SwitchRow {
            node: root.node; name: "chromaSplitEnabled"
            label: qsTr("Chromatic separation")
            info: qsTr("Pulls red and blue apart along the radius, the way a cheap "
                       + "lens fringes toward the edges of the frame.")
            details: qsTr("The split runs outward from the circle's centre when "
                          + "the circle is on, and from the centre of the canvas "
                          + "when it is not — so the fringe grows with the "
                          + "distance from that point rather than sitting evenly "
                          + "across the picture.")
        }
        ChoiceRow {
            visible: root.node?.chromaSplitEnabled === true
            node: root.node; name: "chromaSplitDirection"
            label: qsTr("Direction")
            info: qsTr("Outward from the centre in every direction, or only to the "
                       + "sides.")
            details: qsTr("Sideways is for the bars of a spectrum: red and blue show "
                          + "at the sides of each bar, and the tops keep their own "
                          + "colour.")
            options: [
                { text: qsTr("Outward"), value: "outward" },
                { text: qsTr("Sideways"), value: "sideways" }
            ]
        }
        NumberRow {
            visible: root.node?.chromaSplitEnabled === true
            node: root.node; name: "chromaSplitStrength"
            label: qsTr("Strength")
            info: qsTr("How solid the red and blue are. Lower is fainter, like a "
                       + "ghost of the picture; 0 is no separation at all.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.node?.chromaSplitEnabled === true
            node: root.node; name: "chromaSplitAmount"
            label: qsTr("Separation")
            info: qsTr("How far apart the red and blue samples are pulled, as a "
                       + "fraction of the canvas height. Small values do a lot.")
            from: 0; to: 0.05; step: 0.001
        }
        NumberRow {
            visible: root.node?.chromaSplitEnabled === true
            node: root.node; name: "chromaSplitSmear"
            label: qsTr("Smear")
            info: qsTr("Blurs each colour along the direction it is pulled. 0 leaves "
                       + "three sharp copies; 1 melts them into a rainbow streak.")
            details: qsTr("A share of Separation rather than a distance of its own, so "
                          + "linking Separation to the kick makes the picture streak "
                          + "outward on every hit and settle sharp again after it.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.node?.chromaSplitEnabled === true
            node: root.node; name: "chromaSplitKeep"
            label: qsTr("Keep colour")
            info: qsTr("How much of the layer's own colour stays in place. 0 is the "
                       + "plain separation; higher keeps the colour, with red and "
                       + "blue only at its edges.")
            details: qsTr("For anything thin, like the rim of a spectrum. Once "
                          + "Separation is wider than the rim, red and blue are all "
                          + "that is left of it, and this puts its own colour back. "
                          + "The fringe takes on the same colour, and at 1 there is "
                          + "no red or blue left.")
            from: 0; to: 1
        }
    }

    Section {
        title: qsTr("Circle")
        key: "blur.circle"

        SwitchRow {
            node: root.node; name: "maskEnabled"
            label: qsTr("Limit to circle")
            info: qsTr("Confines all three effects to a circle, instead of "
                       + "applying them evenly across the frame.")
            details: qsTr("The circle scales how much effect each pixel gets, from "
                          + "full at the centre to none outside the soft edge. "
                          + "With Invert on it is the other way round, which is "
                          + "how you get a sharp subject in the middle and a "
                          + "smeared, fringing frame around it.\n\n"
                          + "The circle is a circle at any aspect ratio, and both "
                          + "its centre and its radius are fractions of the canvas "
                          + "— the radius of its height — so it sits in the same "
                          + "place at every export resolution.")
        }
        CheckRow {
            visible: root.node?.maskEnabled === true
            node: root.node; name: "maskInvert"
            label: qsTr("Invert")
            info: qsTr("Off blurs what is inside the circle. On blurs everything "
                       + "outside it and leaves the inside sharp.")
        }
        NumberRow {
            visible: root.node?.maskEnabled === true
            node: root.node; name: "maskX"
            label: qsTr("Centre X")
            info: qsTr("Where the circle sits across the canvas: 0 is the left "
                       + "edge, 1 the right.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.node?.maskEnabled === true
            node: root.node; name: "maskY"
            label: qsTr("Centre Y")
            info: qsTr("Where the circle sits down the canvas: 0 is the top, 1 the "
                       + "bottom.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.node?.maskEnabled === true
            node: root.node; name: "maskRadius"
            label: qsTr("Radius")
            info: qsTr("The size of the circle, as a fraction of the canvas "
                       + "height.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.node?.maskEnabled === true
            node: root.node; name: "maskSoftness"
            label: qsTr("Soft edge")
            info: qsTr("How gradually the effect falls off at the circle's edge, "
                       + "as a fraction of its radius.")
            details: qsTr("0 is a hard cut. 1 spreads the transition from the "
                          + "centre all the way out to twice the radius, which is "
                          + "what stops the edge of the circle reading as an edge "
                          + "in the picture.")
            from: 0; to: 1
        }
    }
}
