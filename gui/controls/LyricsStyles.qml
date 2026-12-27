import QtQuick

// Ways for a line of lyrics to come on or to go off, one click each.
StyleButtons {
    id: root

    /// "in" or "out"
    required property string way

    prefix: root.way
    // As on a new node, which is what the channels do that Krave takes after.
    start: ({
        Time: 0.2, Pieces: "line", Overlap: 0.5, Order: "forward", Fade: true,
        SlideX: 0, SlideY: 0, Zoom: 1, Turn: 0, Blur: 0, Movement: "even"
    })
    styles: [
        { key: "fade", text: qsTr("Fade"), changes: {} },
        // A line that rose into its place goes on up when it leaves it.
        { key: "rise", text: qsTr("Rise"),
          changes: { Time: 0.4, SlideY: root.way === "in" ? 0.03 : -0.03, Movement: "soft" } },
        { key: "drop", text: qsTr("Drop"),
          changes: { Time: 0.4, SlideY: root.way === "in" ? -0.03 : 0.03, Movement: "soft" } },
        { key: "zoom", text: qsTr("Zoom"), changes: { Time: 0.4, Zoom: 0.6, Movement: "overshoot" } },
        { key: "focus", text: qsTr("Focus"), changes: { Time: 0.4, Blur: 0.02, Zoom: 1.1, Movement: "soft" } },
        { key: "typewriter", text: qsTr("Typewriter"),
          changes: { Time: 0.8, Pieces: "letters", Overlap: 0, Fade: false } },
        { key: "words", text: qsTr("Word by word"),
          changes: { Time: 0.8, Pieces: "words", SlideY: root.way === "in" ? 0.02 : -0.02, Movement: "soft" } }
    ]
}
