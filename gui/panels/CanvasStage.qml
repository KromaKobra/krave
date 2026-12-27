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

    property string zoom: "fit"
    property bool guidesVisible: false
    /// The node whose element is shown by fading all the others, or 0.
    property int pointedId: 0

    /// A node was selected by a click in here.
    signal nodePicked(int nodeId)

    readonly property real fittedWidth: Math.max(
        80, Math.min(view.width - margin * 2, (view.height - margin * 2) * aspect))
    readonly property real frameWidth: zoom === "fit" ? fittedWidth : project.canvasWidth
    readonly property real frameHeight: frameWidth / aspect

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
                    value: root.zoom
                    model: [
                        { text: qsTr("Fit"), value: "fit",
                          tip: qsTr("Scale the canvas to the panel") },
                        { text: qsTr("100%"), value: "full",
                          tip: qsTr("One canvas pixel to one screen pixel") }
                    ]
                    onEdited: value => root.zoom = value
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
            contentWidth: Math.max(width, root.frameWidth + root.margin * 2)
            contentHeight: Math.max(height, root.frameHeight + root.margin * 2)
            boundsBehavior: Flickable.StopAtBounds

            T.ScrollBar.vertical: ScrollBar { }
            T.ScrollBar.horizontal: ScrollBar { }

            Item {
                width: view.contentWidth
                height: view.contentHeight

                // It lets go of what turns out to be a drag, and at 100% that scrolls.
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

                    anchors.centerIn: parent
                    width: root.frameWidth
                    height: root.frameHeight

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
                        pointedId: caption.pointedId || root.pointedId
                        selectedIds: nodeGraph.selectedIds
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
