pragma Singleton

import QtQuick

// All of the node editor's geometry maths, in one place.
//
// ------------------------------------------------------------------------
// WHY THIS FILE EXISTS: mapToItem IS NOT BINDING-REACTIVE.
// ------------------------------------------------------------------------
//
// QML cannot track an `x`/`y` dependency through mapToItem, so an edge endpoint
// computed that way is correct on first paint and then stops following the node it
// is attached to. There is no warning; it simply never updates again.
//
// So every endpoint here is pure ARITHMETIC over graphX/graphY. Those are real
// properties with a NOTIFY signal, so anything binding to these functions tracks a
// dragged node for free. mapToItem is fine inside an event handler, where it runs
// once rather than being re-evaluated -- which is exactly where NodeCard and
// GraphCanvas use it.
//
// ------------------------------------------------------------------------
// THREE KINDS OF COORDINATES
// ------------------------------------------------------------------------
//
//   saved    graphX/graphY, what the project file has. From when a card was 176 px wide.
//   layout   what this file answers in: pixels at 100% zoom, for ONE look. Looks differ in
//            how large a card is, so each draws the same saved positions closer together or
//            further apart, and none of them ever writes one back.
//   screen   layout, scaled and moved by the view (GraphCanvas).
//
// `look` in every function below is an entry of `looks`. What has to stay the same size on
// screen, whatever the zoom -- a line's thickness, how far a port reaches -- is not known
// here: the caller divides it by the zoom.
//
// Flow is top to bottom: inputs spread across a node's TOP edge, the single output
// centred on the BOTTOM edge. Downstream is down.
QtObject {
    /// Card size, and how far apart Arrange puts two cards: `column` and `row`.
    ///
    /// `stepX` and `stepY` are the grid, which cards snap to and the background shows. To the
    /// side a step is a little more than half a card, so that two of them clear it. A column is
    /// two and a row is one or two, so that a node moved in an arranged graph can line up with
    /// the rest again.
    ///
    /// `beside` is how wide the picture is to the left of the name, and `above` how high it is
    /// over it. Neither: the card is only a name.
    readonly property var looks: ({
        names: { width: 112, height: 28, column: 128, row: 64, stepX: 64, stepY: 64,
                 beside: 0, above: 0 },
        small: { width: 138, height: 34, column: 160, row: 64, stepX: 80, stepY: 64,
                 beside: 56, above: 0 },
        big: { width: 104, height: 80, column: 128, row: 112, stepX: 64, stepY: 56,
               beside: 0, above: 58 }
    })

    readonly property int portRadius: 4

    // Arrange's own numbers (NodeGraph::autoLayout), in saved coordinates.
    readonly property int savedMargin: 40
    readonly property int savedColumn: 224
    readonly property int savedRow: 150

    // ---------------------------------------------------------------- positions

    /// The top left corner of a node's card. Of anything with a graphX and a graphY.
    function nodePos(node, look) {
        if (!node)
            return Qt.point(0, 0)
        return Qt.point((node.graphX - savedMargin) * look.column / savedColumn,
                        (node.graphY - savedMargin) * look.row / savedRow)
    }

    /// The graphX/graphY that puts a card's corner at (x, y).
    function toSaved(x, y, look) {
        return Qt.point(x * savedColumn / look.column + savedMargin,
                        y * savedRow / look.row + savedMargin)
    }

    /// How much graphX/graphY change by when a card moves this far.
    ///
    /// For moving several at once: each keeps its own saved position and has the same added,
    /// so that nothing between them is rounded.
    function toSavedDistance(dx, dy, look) {
        return Qt.point(dx * savedColumn / look.column, dy * savedRow / look.row)
    }

    /// Where input port `i` of `n` is along the top edge.
    ///
    /// Spread evenly at (i+1)/(n+1) across the width, so two ports sit at a third
    /// and two thirds rather than hard against the corners.
    function inputOffset(i, n, look) {
        return look.width * (i + 1) / (n + 1)
    }

    /// Centre of input port `i` of `n`.
    function inputPos(node, i, n, look) {
        const at = nodePos(node, look)
        return Qt.point(at.x + inputOffset(i, n, look), at.y)
    }

    /// Centre of the output port.
    function outputPos(node, look) {
        const at = nodePos(node, look)
        return Qt.point(at.x + look.width / 2, at.y + look.height)
    }

    // -------------------------------------------------------------------- pipes

    /// The way of a pipe from p1 down to p2, as SVG path data.
    ///
    /// Curved, it leaves and arrives straight up and down, because the graph flows that way:
    /// two pipes into neighbouring ports stay apart. The bow grows with the distance, so that
    /// short hops stay gentle and long ones bow properly, and has a floor so that no distance
    /// at all is still a curve.
    ///
    /// Squared, it goes down, across halfway, and down.
    function pipePath(p1, p2, squared, look) {
        if (!squared) {
            const bow = Math.max(14, Math.abs(p2.y - p1.y) * 0.4)
            return `M ${p1.x} ${p1.y} C ${p1.x} ${p1.y + bow} ${p2.x} ${p2.y - bow} ${p2.x} ${p2.y}`
        }

        const stub = 12
        if (p2.y - p1.y >= stub) {
            const across = (p1.y + p2.y) / 2
            return rounded([p1, Qt.point(p1.x, across), Qt.point(p2.x, across), p2])
        }
        // The target is not below, so it has to go back up -- between the two cards, or past
        // the side of both where there is no between.
        const beside = Math.abs(p2.x - p1.x) > look.width * 1.5
        const back = beside ? (p1.x + p2.x) / 2 : Math.max(p1.x, p2.x) + look.width * 0.75
        return rounded([p1, Qt.point(p1.x, p1.y + stub), Qt.point(back, p1.y + stub),
                        Qt.point(back, p2.y - stub), Qt.point(p2.x, p2.y - stub), p2])
    }

    /// Straight lines through `points`, with the corners taken off.
    function rounded(points) {
        const radius = 7
        let path = `M ${points[0].x} ${points[0].y}`
        for (let i = 1; i < points.length - 1; ++i) {
            const corner = points[i]
            // A point `r` away from the corner on the way to `to`, or halfway there if that is
            // nearer, so that two corners close together share what there is.
            const towards = to => {
                const length = Math.hypot(to.x - corner.x, to.y - corner.y)
                const r = length > 0 ? Math.min(radius, length / 2) / length : 0
                return Qt.point(corner.x + (to.x - corner.x) * r, corner.y + (to.y - corner.y) * r)
            }
            const a = towards(points[i - 1])
            const b = towards(points[i + 1])
            path += ` L ${a.x} ${a.y} Q ${corner.x} ${corner.y} ${b.x} ${b.y}`
        }
        const end = points[points.length - 1]
        return path + ` L ${end.x} ${end.y}`
    }

    // ----------------------------------------------------------- dashed lines
    //
    // These join a node to a setting of another, not to a port, so they keep to the sides
    // of the cards and leave the top and bottom to the wires.

    /// Where a dashed line meets two cards: { p1, p2, d1, d2 }. `d` is which way it sets
    /// off from that card, +1 for right and -1 for left.
    ///
    /// Between the sides that face each other. Cards one above the other have none, so
    /// there it leaves and enters on the right and bows out round them.
    function driveEnds(from, to, look) {
        const dx = nodePos(to, look).x - nodePos(from, look).x
        const stacked = Math.abs(dx) < look.width
        const d1 = stacked || dx > 0 ? 1 : -1
        const d2 = stacked || dx < 0 ? 1 : -1
        return { p1: sidePos(from, d1, look), p2: sidePos(to, d2, look), d1: d1, d2: d2 }
    }

    /// Halfway down one side of a card.
    function sidePos(node, side, look) {
        const at = nodePos(node, look)
        return Qt.point(at.x + (side > 0 ? look.width : 0), at.y + look.height / 2)
    }

    /// The curve's control point beside end 1 or end 2. Straight out sideways, where
    /// a pipe's are straight down.
    function driveControl(ends, end) {
        const reach = Math.max(28, Math.abs(ends.p2.x - ends.p1.x) * 0.4)
        return end === 1 ? Qt.point(ends.p1.x + ends.d1 * reach, ends.p1.y)
                         : Qt.point(ends.p2.x + ends.d2 * reach, ends.p2.y)
    }

    /// The point halfway along the curve.
    function driveMid(ends) {
        const c1 = driveControl(ends, 1)
        const c2 = driveControl(ends, 2)
        return Qt.point((ends.p1.x + 3 * c1.x + 3 * c2.x + ends.p2.x) / 8,
                        (ends.p1.y + 3 * c1.y + 3 * c2.y + ends.p2.y) / 8)
    }

    /// Where the middle of a dashed line's label goes, for a label of this size.
    ///
    /// Halfway along the line -- unless one of its own two cards is there. Cards are drawn
    /// over the lines, and two side by side leave less of a gap than a couple of words
    /// need, so then it goes underneath them both.
    function driveLabel(from, to, width, height, look) {
        const mid = driveMid(driveEnds(from, to, look))
        const a = nodePos(from, look)
        const b = nodePos(to, look)
        const hidden = at => mid.x + width / 2 > at.x && mid.x - width / 2 < at.x + look.width
            && mid.y + height / 2 > at.y && mid.y - height / 2 < at.y + look.height
        if (!hidden(a) && !hidden(b))
            return mid
        return Qt.point(mid.x, Math.max(a.y, b.y) + look.height + height)
    }

    // ----------------------------------------------------------------- dropping

    /// The nearest input port within `reach` of (x, y) that would accept an output of
    /// `outKind`, or null.
    ///
    /// Returns { nodeId, port, pos }. `excludeId` is the node being dragged FROM:
    /// a node cannot feed itself, and offering its own inputs as targets reads as a
    /// bug even though canLink would refuse.
    function hitTestInput(graph, x, y, outKind, excludeId, look, reach) {
        let best = null
        let bestDistance = reach * reach

        for (let row = 0; row < graph.count; ++row) {
            const node = graph.nodeAt(row)
            if (!node || node.nodeId === excludeId)
                continue

            const ports = graph.portsFor(node.typeId)
            for (let i = 0; i < ports.length; ++i) {
                if (ports[i].accepts.indexOf(outKind) < 0)
                    continue

                const p = inputPos(node, i, ports.length, look)
                const dx = p.x - x
                const dy = p.y - y
                const d2 = dx * dx + dy * dy
                if (d2 <= bestDistance) {
                    bestDistance = d2
                    best = { nodeId: node.nodeId, port: ports[i].name, pos: p }
                }
            }
        }
        return best
    }
}
