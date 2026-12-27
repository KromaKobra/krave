// The preview: a letterboxed VisualizerCanvas at the project's aspect ratio, so
// what the user sees is exactly what gets exported, only smaller.
//
// Nothing in this file draws into the canvas item itself -- the zoom controls and
// the composition guides sit above it -- so the export path renders the same tree
// without any editor chrome leaking into the frame.
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Quilt.Style
import Quilt.Controls

import krave
import krave.canvas
import "../controls"
import "../stage"

Item {
    id: root

    readonly property real aspect: project.canvasHeight > 0
        ? project.canvasWidth / project.canvasHeight : 16 / 9
    readonly property int margin: 22

    // Where somebody is looking. Set by fit() and place() only, and never saved: it is not part
    // of the project.
    /// Is all of the canvas in view, following the size of the panel?
    property bool fitted: true
    /// Pixels on screen to one of the canvas's, for when it is not.
    property real zoom: 1
    readonly property real smallestZoom: 0.1
    readonly property real largestZoom: 8
    /// The same, fitted or not.
    readonly property real shown: root.frameWidth / project.canvasWidth

    property bool guidesVisible: false
    /// The node whose element is shown by fading all the others, or 0.
    property int pointedId: 0

    /// A node was selected by a click in here.
    signal nodePicked(int nodeId)

    readonly property real fittedWidth: Math.max(
        80, Math.min(view.width - margin * 2, (view.height - margin * 2) * aspect))
    readonly property real frameWidth: fitted ? fittedWidth : project.canvasWidth * zoom
    readonly property real frameHeight: frameWidth / aspect
    /// How wide the canvas item is laid out. Not past the canvas's own size, or what fits: every
    /// blur and every copy of an element is a texture that large, and at 800% no graphics card
    /// has one. From there on it is scaled, which also shows the pixels the video will have.
    readonly property real pictureWidth: Math.min(
        frameWidth, Math.max(project.canvasWidth, fittedWidth))

    function fit() {
        view.cancelFlick()
        root.fitted = true
        view.contentX = 0
        view.contentY = 0
    }

    function zoomToFull() {
        root.zoomAt(1, view.width / 2, view.height / 2)
        // On whole pixels, where one of the canvas is one of the screen.
        const corner = root.corner()
        root.place(1, Math.round(corner.x), Math.round(corner.y))
    }

    /// Zoom, with what is at this point of the view staying there.
    function zoomAt(to, x, y) {
        // What fits a very small or a very large panel can be past either end already.
        const next = Math.max(Math.min(root.smallestZoom, root.shown),
                              Math.min(Math.max(root.largestZoom, root.shown), to))
        const corner = root.corner()
        const by = next / root.shown
        root.place(next, x - (x - corner.x) * by, y - (y - corner.y) * by)
    }

    /// Where the frame's corner is in the view.
    function corner() {
        return Qt.point(frame.x - view.contentX, frame.y - view.contentY)
    }

    /// Show it at this zoom with its corner at this point of the view, or as near to that as
    /// leaves some of it in the middle.
    function place(zoom, left, top) {
        // It may still be gliding from a flick or a turn of the wheel.
        view.cancelFlick()
        root.zoom = zoom
        root.fitted = false
        view.contentX = Math.max(0, Math.min(root.frameWidth, frame.x - left))
        view.contentY = Math.max(0, Math.min(root.frameHeight, frame.y - top))
    }

    Rectangle {
        anchors.fill: parent
        color: Appearance.colors.stage
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ------------------------------------------------------------ toolbar
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 44

            Row {
                anchors.centerIn: parent
                spacing: Theme.metrics.spacing

                SegmentedButton {
                    width: 116
                    anchors.verticalCenter: parent.verticalCenter
                    // Neither, at any other zoom.
                    value: root.fitted ? "fit" : Math.abs(root.zoom - 1) < 0.0005 ? "full" : ""
                    model: [
                        { text: qsTr("Fit"), value: "fit",
                          tip: qsTr("Scale the canvas to the panel") },
                        { text: qsTr("100%"), value: "full",
                          tip: qsTr("One canvas pixel to one screen pixel") }
                    ]
                    onEdited: value => value === "fit" ? root.fit() : root.zoomToFull()
                }
                Tag {
                    anchors.verticalCenter: parent.verticalCenter
                    // Room for "800%", so that the row stands still while this changes.
                    width: Math.max(implicitWidth, 48)
                    text: qsTr("%1%").arg(Math.round(root.shown * 100))
                }
                Tag {
                    anchors.verticalCenter: parent.verticalCenter
                    text: project.canvasWidth + " × " + project.canvasHeight
                }
                Tag {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("%1 fps").arg(exportController.fps)
                }
            }

            IconButton {
                anchors { right: parent.right; rightMargin: Theme.metrics.spacingLarge
                          verticalCenter: parent.verticalCenter }
                iconName: "frame-corners"
                checkable: true
                checked: root.guidesVisible
                tip: qsTr("Composition guides")
                onClicked: root.guidesVisible = !root.guidesVisible
            }
        }

        // ------------------------------------------------------------- canvas
        Flickable {
            id: view

            Layout.fillWidth: true
            Layout.fillHeight: true

            clip: true
            // Half a view of room on every side, so that any point of the canvas can be brought
            // to the middle, and zooming in can leave one near its edge under the pointer.
            contentWidth: root.fitted ? width : root.frameWidth + width
            contentHeight: root.fitted ? height : root.frameHeight + height
            boundsBehavior: Flickable.StopAtBounds

            T.ScrollBar.vertical: ScrollBar { }
            T.ScrollBar.horizontal: ScrollBar { }

            // Over all of it, and only for the middle button and Ctrl+scroll: every other press
            // and turn of the wheel falls through to what is below. The same drag idiom as
            // everywhere else.
            MouseArea {
                id: panArea

                // Not in the content, which moves under the pointer.
                parent: view
                anchors.fill: parent
                acceptedButtons: Qt.MiddleButton
                preventStealing: true
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.ArrowCursor

                property point origin: Qt.point(0, 0)
                property point startCorner: Qt.point(0, 0)

                onPressed: (mouse) => {
                    view.cancelFlick()
                    view.forceActiveFocus(Qt.MouseFocusReason)
                    panArea.origin = Qt.point(mouse.x, mouse.y)
                    panArea.startCorner = root.corner()
                }
                onPositionChanged: (mouse) => {
                    if (!pressed)
                        return
                    root.place(root.shown,
                               panArea.startCorner.x + mouse.x - panArea.origin.x,
                               panArea.startCorner.y + mouse.y - panArea.origin.y)
                }
                onWheel: (wheel) => {
                    if (!(wheel.modifiers & Qt.ControlModifier)) {
                        wheel.accepted = false
                        return
                    }
                    if (wheel.angleDelta.y !== 0)
                        root.zoomAt(root.shown * Math.pow(1.2, wheel.angleDelta.y / 120),
                                    wheel.x, wheel.y)
                }
            }

            Item {
                width: view.contentWidth
                height: view.contentHeight

                // It lets go of what turns out to be a drag, and that scrolls unless it is fitted.
                TapHandler {
                    onTapped: point => {
                        // The user is done with whatever field had the keyboard, as after a
                        // press in the graph.
                        view.forceActiveFocus(Qt.MouseFocusReason)
                        if (!exportController.exporting)
                            picker.pick(point.position.x - frame.x, point.position.y - frame.y)
                    }
                }

                Item {
                    id: frame

                    // In the middle, but not with anchors.centerIn: that goes to the nearest whole
                    // pixel, and what is under the pointer would slip at every step of the zoom.
                    x: root.fitted ? Math.round((parent.width - width) / 2)
                                   : (parent.width - width) / 2
                    y: root.fitted ? Math.round((parent.height - height) / 2)
                                   : (parent.height - height) / 2
                    width: root.frameWidth
                    height: root.frameHeight

                    // Only what is made of the picture is magnified with it. The lines below are
                    // as thin at any zoom.
                    Item {
                        id: magnifier

                        width: root.pictureWidth
                        height: root.pictureWidth / root.aspect
                        scale: root.frameWidth / root.pictureWidth
                        transformOrigin: Item.TopLeft

                        VisualizerCanvas {
                            id: picture

                            anchors.fill: parent
                            // An export ends at the frame, so this does.
                            clip: true
                            layers: nodeGraph.renderList
                            canvasColor: project.canvasColor
                            projectHeight: project.canvasHeight
                        }

                        CanvasMarks {
                            anchors.fill: parent
                            picture: picture
                            magnified: magnifier.scale
                            pointedId: caption.pointedId || root.pointedId
                            selectedIds: nodeGraph.selectedIds
                        }
                    }

                    // The canvas is often near-black against a near-black stage;
                    // this hairline makes the exported frame's bounds obvious.
                    Rectangle {
                        anchors.fill: parent
                        color: "transparent"
                        border.width: 1
                        border.color: Theme.palette.border
                    }

                    // ------------------------------------------------- guides
                    Item {
                        anchors.fill: parent
                        visible: root.guidesVisible

                        Repeater {
                            model: [1 / 3, 2 / 3]
                            delegate: Rectangle {
                                required property real modelData
                                x: Math.round(frame.width * modelData)
                                width: 1
                                height: frame.height
                                color: Theme.alpha(Theme.palette.text, 0.18)
                            }
                        }

                        Repeater {
                            model: [1 / 3, 2 / 3]
                            delegate: Rectangle {
                                required property real modelData
                                y: Math.round(frame.height * modelData)
                                height: 1
                                width: frame.width
                                color: Theme.alpha(Theme.palette.text, 0.18)
                            }
                        }

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: Math.round(Math.min(frame.width, frame.height) * 0.05)
                            color: "transparent"
                            radius: 4
                            border.width: 1
                            border.color: Theme.alpha(Theme.palette.accent, 0.45)
                        }
                    }

                    // -------------------------------------- blur mask guide
                    //
                    // Where the selected blur node's circle falls, drawn ABOVE
                    // the canvas item like every other guide here and therefore
                    // impossible to leak into an exported frame.
                    //
                    // Shown whenever a blur with its circle on is selected, not
                    // gated on the guides toggle: those are permanent framing
                    // aids, this one is the readout for a control the user is
                    // actively dragging.
                    //
                    // Nothing here is draggable. No gizmo of any kind exists in
                    // this editor yet, and the circle is moved and sized from
                    // the inspector's sliders.
                    //
                    // Drawn in canvas coordinates, so it shows where the mask
                    // sits BEFORE any enclosing Transform -- which is where it
                    // is authored. A blur inside a scaled transform has its
                    // circle scaled with the group (see LayerFrame), and the
                    // guide does not follow that; it would have to be drawn per
                    // layer rather than per node to do so.
                    Item {
                        id: maskGuide

                        readonly property var node: {
                            const n = nodeGraph.selectedNode
                            return (n && n.typeId === "blur" && n.maskEnabled) ? n : null
                        }

                        anchors.fill: parent
                        visible: maskGuide.node !== null

                        // Plain arithmetic over frameWidth/frameHeight rather
                        // than mapToItem: only the former registers as a QML
                        // dependency, so only the former follows a slider.
                        Repeater {
                            // The radius itself, then the two ends of the soft
                            // edge -- which is where the falloff actually
                            // starts and stops mattering.
                            model: [
                                { scale: 1, alpha: 0.55 },
                                { scale: 1 - (maskGuide.node ? maskGuide.node.maskSoftness : 0),
                                  alpha: 0.22 },
                                { scale: 1 + (maskGuide.node ? maskGuide.node.maskSoftness : 0),
                                  alpha: 0.22 }
                            ]

                            delegate: Rectangle {
                                required property var modelData

                                // maskRadius is a fraction of canvas HEIGHT, so
                                // the guide is round at any aspect ratio -- the
                                // same convention the shader's mask uses.
                                readonly property real r: Math.max(
                                    0, (maskGuide.node ? maskGuide.node.maskRadius : 0)
                                       * modelData.scale * root.frameHeight)

                                x: (maskGuide.node ? maskGuide.node.maskX : 0.5)
                                   * root.frameWidth - r
                                y: (maskGuide.node ? maskGuide.node.maskY : 0.5)
                                   * root.frameHeight - r
                                width: r * 2
                                height: r * 2
                                radius: r
                                color: "transparent"
                                border.width: 1
                                border.color: Theme.alpha(Theme.palette.accent, modelData.alpha)
                            }
                        }
                    }
                }
            }
        }

        // ------------------------------------------------------------ caption
        CanvasCaption {
            id: caption

            Layout.fillWidth: true
            Layout.bottomMargin: Theme.metrics.spacingTiny
            onChosen: nodeId => root.choose(nodeId)
        }
    }

    // ------------------------------------------------------------- a click on it
    ElementPicker {
        id: picker

        picture: picture
        magnified: magnifier.scale

        /// Where the last click was that found something.
        property point last: Qt.point(-1, -1)

        // The front one. Where there was a click just before, the one behind the one that got
        // selected by it, and after the last the first again: what is behind something else can
        // be got at no other way.
        onPicked: (at, ids) => {
            const again = Math.hypot(at.x - picker.last.x, at.y - picker.last.y) <= 4
            const now = nodeGraph.selectedIds.length === 1 && again
                ? ids.indexOf(nodeGraph.selectedIds[0]) : -1
            picker.last = at
            if (ids.length === 0) {
                nodeGraph.selectedIds = []
                return
            }
            root.choose(ids[(now + 1) % ids.length])
            caption.found = ids
        }
    }

    function choose(nodeId) {
        nodeGraph.selectedNodeId = nodeId
        root.nodePicked(nodeId)
    }

    PictureTaker { picture: picture }

    // ---------------------------------------------------------- fps readout
    //
    // Measured from frames the scene graph actually presented, not from the
    // spectrum tick -- the point is to see when rendering fails to keep up with
    // the 16 ms preview cadence. Sits in the stage's corner rather than the
    // canvas frame's so it stays put when the canvas is zoomed or scrolled.
    Item {
        id: fpsMeter

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: Theme.metrics.spacing
        implicitWidth: fpsPill.width
        implicitHeight: fpsPill.height

        property int frames: 0
        property real fps: 0

        FrameAnimation {
            running: true
            onTriggered: fpsMeter.frames++
        }

        // Counting over a window rather than inverting a single frame time: one
        // long frame should not make the number leap about.
        Timer {
            interval: 500
            repeat: true
            running: true
            onTriggered: {
                fpsMeter.fps = fpsMeter.frames * 1000 / interval
                fpsMeter.frames = 0
            }
        }

        Rectangle {
            id: fpsPill

            width: fpsLabel.implicitWidth + Theme.metrics.spacing * 2
            height: fpsLabel.implicitHeight + 6
            radius: 4
            color: Theme.alpha(Theme.palette.canvas, 0.72)
            border.width: 1
            border.color: Theme.palette.border

            Label {
                id: fpsLabel

                anchors.centerIn: parent
                text: qsTr("%1 fps").arg(Math.round(fpsMeter.fps))
                textStyle: "monoSmall"
            }
        }
    }
}
