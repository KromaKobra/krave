// One connection: from a node's output to a port on another's top.
//
// Every coordinate here is arithmetic over the two nodes' graphX/graphY via
// GraphLayout, so the curve follows a dragged node live. Nothing in this file calls
// mapToItem -- see GraphLayout's header for why that would silently stop updating.
import QtQuick
import QtQuick.Shapes
import Quilt.Style

import krave

Shape {
    id: link

    /// A connection record from NodeGraph.connections().
    required property var edge
    /// The GraphCanvas, for the look, the zoom and the selection.
    required property var canvas

    readonly property point p1: GraphLayout.outputPos(link.edge.fromNode, link.canvas.metrics)
    readonly property point p2: GraphLayout.inputPos(link.edge.toNode, link.edge.portIndex,
                                                    link.edge.portCount, link.canvas.metrics)
    readonly property bool touchesSelection:
        link.canvas.selection[link.edge.fromId] === true
        || link.canvas.selection[link.edge.toId] === true

    // As Quilt's Icon does: the curve renderer keeps a 2 px stroke clean at any angle,
    // and these are mostly diagonal.
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        strokeColor: Theme.alpha(Appearance.colors.portColor(link.edge.kind),
                                 link.touchesSelection ? 1.0 : 0.7)
        // The same on screen at any zoom, or a large graph seen whole is one of hairlines.
        strokeWidth: (link.touchesSelection ? 2.5 : 2) / link.canvas.zoom
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin

        PathSvg {
            path: GraphLayout.pipePath(link.p1, link.p2, GraphSettings.squaredPipes,
                                       link.canvas.metrics)
        }
    }
}
