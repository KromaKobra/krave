import QtQuick
import Quilt.Controls

// The inspector of a node that is drawn: how it is composited and where it sits.
//
// For VisualNode's subclasses and nothing else. Placement and compositing live there, so a
// separator, a transform or the output node genuinely has no box on the canvas, and rows
// for one would edit nothing.
NodeInspector {
    id: root

    LayerSection { node: root.node }
    PlacementSection { node: root.node }
    WiggleSection { node: root.node }
}
