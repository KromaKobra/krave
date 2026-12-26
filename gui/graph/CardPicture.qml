import QtQuick

import krave

// What a node looks like, on its card: its part of the finished picture, close up.
//
// Audio has no such thing, and gets a small drawing of what it hears instead.
//
// Asks for its picture only while the card can be seen. Who takes them, and off what, is in
// stage/PictureTaker.qml.
Item {
    id: root

    required property var node
    /// Whether the card is anywhere in the panel, and the panel anywhere to be seen.
    required property bool inView
    /// How far the graph is zoomed in.
    required property real zoom
    /// How round each corner is: { topLeft, topRight, bottomLeft }.
    required property var corners

    readonly property bool hears:
        root.node !== null && (root.node.typeId === "audio" || root.node.typeId === "separator")
    /// Nowhere in the finished picture.
    readonly property bool absent:
        root.node !== null && elementPictures.revision >= 0
        && elementPictures.isAbsent(root.node.nodeId)

    // -------------------------------------------------------------- asking for it

    readonly property int wants: root.inView && root.node && !root.hears ? root.node.nodeId : 0
    /// The node that has been asked for. By its number, because on the way out it is gone.
    property int asked: 0

    function ask(nodeId) {
        if (root.asked === nodeId)
            return
        if (root.asked)
            elementPictures.want(root.asked, false)
        root.asked = nodeId
        if (nodeId)
            elementPictures.want(nodeId, true)
    }

    onWantsChanged: root.ask(root.wants)
    Component.onCompleted: root.ask(root.wants)
    Component.onDestruction: root.ask(0)

    // -------------------------------------------------------------------- showing

    Image {
        id: picture

        visible: false
        source: !root.hears && root.node && elementPictures.revision >= 0
            ? elementPictures.sourceOf(root.node.nodeId) : ""
        // Put together on another thread, and until it is there the last one stays.
        asynchronous: true
        retainWhileLoading: true
        cache: false
        mipmap: true
    }

    // What is behind the sound's bars, and what a dimmed picture is dimmed to.
    Rectangle {
        anchors.fill: parent
        topLeftRadius: root.corners.topLeft
        topRightRadius: root.corners.topRight
        bottomLeftRadius: root.corners.bottomLeft
        color: Appearance.colors.stage
    }

    ShaderEffect {
        readonly property var source: picture
        readonly property size size: Qt.size(width, height)
        readonly property real wide: (width / Math.max(1, height))
            / (Math.max(1, picture.implicitWidth) / Math.max(1, picture.implicitHeight))
        readonly property size crop: picture.implicitWidth > 0
            ? Qt.size(Math.min(1, wide), Math.min(1, 1 / wide)) : Qt.size(1, 1)
        readonly property real square: 4
        readonly property real pixel: 1 / root.zoom
        readonly property vector4d radii: Qt.vector4d(root.corners.topLeft, root.corners.topRight,
                                                      0, root.corners.bottomLeft)
        readonly property color light: Appearance.colors.checkerLight
        readonly property color dark: Appearance.colors.checkerDark

        visible: !root.hears
        anchors.fill: parent
        opacity: root.absent ? 0.4 : 1
        fragmentShader: "qrc:/qt/qml/krave/graph/shaders/card_picture.frag.qsb"
    }

    Loader {
        active: root.hears
        anchors { fill: parent; margins: 4 }
        sourceComponent: HeardRange { node: root.node }
    }
}
