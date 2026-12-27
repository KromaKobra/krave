import QtQuick
import Quilt.Controls

import "../controls"

// How a line of lyrics comes on, or how it goes off: the same settings, of which the node has
// two sets. Coming on, they say what a piece is like before; going off, what it is like after.
Section {
    id: root

    /// As on NodeInspector.
    required property var node
    /// "in" or "out", which is what the names of the settings start with.
    required property string way

    readonly property bool comesOn: root.way === "in"
    readonly property bool splits: root.node !== null && root.node[root.way + "Pieces"] !== "line"

    title: root.comesOn ? qsTr("Coming on") : qsTr("Going off")
    key: "lyrics." + root.way

    LyricsStyles { node: root.node; way: root.way }
    NumberRow {
        node: root.node; name: root.way + "Time"
        label: qsTr("Time")
        info: root.comesOn ? qsTr("How long the whole line takes to come on.")
                           : qsTr("How long the whole line takes to go off.")
        details: qsTr("In seconds of the video. It stays the same when the remix is faster or "
                      + "slower.\n\n"
                      + "A line that is on for less than it takes to come on and go off does both "
                      + "in the time it has.")
        from: 0; to: 3; step: 0.05; unit: "s"
        minimum: 0
    }
    ChoiceRow {
        node: root.node; name: root.way + "Pieces"
        label: qsTr("In pieces")
        info: qsTr("What moves by itself: the whole line, each word, or each letter.")
        options: [
            { text: qsTr("Line"), value: "line" },
            { text: qsTr("Words"), value: "words" },
            { text: qsTr("Letters"), value: "letters" }
        ]
    }
    NumberRow {
        node: root.node; name: root.way + "Overlap"
        label: qsTr("Overlap")
        info: qsTr("How much of a piece's time it shares with the next one: at 0 they go one after "
                   + "another, at 1 all together.")
        from: 0; to: 1
        minimum: 0; maximum: 1
        visible: root.splits
    }
    ComboRow {
        node: root.node; name: root.way + "Order"
        label: qsTr("Order")
        info: qsTr("Which piece goes first. Random is another order for every line, and the same "
                   + "one each time that line is shown.")
        options: [
            { text: qsTr("First to last"), value: "forward" },
            { text: qsTr("Last to first"), value: "backward" },
            { text: qsTr("From the middle"), value: "middle" },
            { text: qsTr("Random"), value: "random" }
        ]
        visible: root.splits
    }
    CheckRow {
        node: root.node; name: root.way + "Fade"
        label: qsTr("Fade")
        info: root.comesOn ? qsTr("From nothing to all of it. Without this a piece is there at "
                                  + "once, as from a typewriter.")
                           : qsTr("From all of it to nothing. Without this a piece is gone at once.")
    }
    NumberRow {
        node: root.node; name: root.way + "SlideX"
        label: qsTr("Slide X")
        info: root.comesOn
              ? qsTr("Where it comes from, as a fraction of canvas width. Above 0 is from the right.")
              : qsTr("Where it goes to, as a fraction of canvas width. Above 0 is to the right.")
        from: -0.5; to: 0.5; step: 0.005
    }
    NumberRow {
        node: root.node; name: root.way + "SlideY"
        label: qsTr("Slide Y")
        info: root.comesOn
              ? qsTr("Where it comes from, as a fraction of canvas height. Above 0 is from below.")
              : qsTr("Where it goes to, as a fraction of canvas height. Above 0 is down.")
        from: -0.5; to: 0.5; step: 0.005
    }
    NumberRow {
        node: root.node; name: root.way + "Zoom"
        label: qsTr("Zoom")
        info: root.comesOn ? qsTr("The size it comes from. 1 is no zoom.")
                           : qsTr("The size it goes to. 1 is no zoom.")
        from: 0; to: 3; step: 0.05
        minimum: 0
    }
    NumberRow {
        node: root.node; name: root.way + "Turn"
        label: qsTr("Turn")
        info: root.comesOn ? qsTr("The angle it comes from, about its own middle.")
                           : qsTr("The angle it goes to, about its own middle.")
        from: -180; to: 180; step: 1; unit: "°"
    }
    NumberRow {
        node: root.node; name: root.way + "Blur"
        label: qsTr("Blur")
        info: root.comesOn
              ? qsTr("How far out of focus it starts, as a fraction of canvas height.")
              : qsTr("How far out of focus it ends, as a fraction of canvas height.")
        from: 0; to: 0.05; step: 0.001
        minimum: 0
    }
    ComboRow {
        node: root.node; name: root.way + "Movement"
        label: qsTr("Movement")
        info: qsTr("Even all the way, soft where it reaches its place, or a little past its place "
                   + "and back.")
        options: [
            { text: qsTr("Even"), value: "even" },
            { text: qsTr("Soft"), value: "soft" },
            { text: qsTr("Overshoot"), value: "overshoot" }
        ]
    }
}
