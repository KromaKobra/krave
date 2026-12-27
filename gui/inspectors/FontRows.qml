import QtQuick

// Which font: its name, its weight, and whether it slants. For every node that writes something,
// which then has `fontFamily`, `fontWeight` and `italic`.
Column {
    id: root

    /// As on NodeInspector.
    required property var node

    readonly property string family: root.node ? root.node.fontFamily : ""
    readonly property int weight: root.node ? root.node.fontWeight : 400

    /// Is the font one from another computer?
    readonly property bool missing: {
        // Through `families`, which says when a font was installed. A method cannot.
        const known = systemFonts.families.length > 0
        return known && !systemFonts.has(root.family)
    }

    width: parent ? parent.width : 0

    ComboRow {
        node: root.node; name: "fontFamily"
        label: qsTr("Font")
        info: qsTr("Any font installed on this computer. Open the list and type to search it.")
        details: qsTr("The project holds the name of the font and not the font. On a computer "
                      + "that does not have it, another one is drawn in its place, so install it "
                      + "there too.\n\n"
                      + "With the list closed, the up and down keys go through the fonts one by "
                      + "one, and the canvas shows each.\n\n"
                      + "System font is the one your desktop uses, which is another on every "
                      + "computer.")
        // A missing one has a line of its own. Without it the field would be empty, and picking
        // anything would lose the name for good.
        options: root.missing
                 ? systemFonts.families.concat([{ text: qsTr("%1 (not installed)").arg(root.family),
                                                  value: root.family }])
                 : systemFonts.families
    }
    InspectorNote {
        visible: root.missing
        warning: true
        text: root.missing ? qsTr("%1 is not installed. %2 is drawn in its place.")
                                 .arg(root.family).arg(systemFonts.drawnFor(root.family))
                           : ""
    }
    ComboRow {
        node: root.node; name: "fontWeight"
        label: qsTr("Weight")
        info: qsTr("How thick the letters are. The list has the weights this font comes in, and "
                   + "bold in any case.")
        options: {
            const weights = systemFonts.weights(root.family)
            return weights.some(weight => weight.value === root.weight)
                ? weights
                : weights.concat([{ text: qsTr("%1 (not in this font)")
                                              .arg(systemFonts.weightName(root.weight)),
                                    value: root.weight }])
        }
    }
    CheckRow {
        node: root.node; name: "italic"
        label: qsTr("Italic")
        info: qsTr("Slants the letters, in the font's own way if it has one.")
    }
}
