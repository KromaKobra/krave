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
// Flow is top to bottom: inputs spread across a node's TOP edge, the single output
// centred on the BOTTOM edge. Downstream is down.
QtObject {
    readonly property int nodeWidth: 176
    readonly property int nodeHeight: 62
    readonly property int nodeHeaderHeight: 24
    readonly property int portRadius: 5
    /// How far from a port centre a dropped connection still lands on it.
    /// Generous on purpose: this number is most of what makes wiring feel good.
    readonly property int snapRadius: 18
    /// Grid step, and the snap a node rounds to when it is let go.
    readonly property int gridStep: 8

    /// Centre of input port `i` of `n`, in graph space.
    ///
    /// Spread evenly at (i+1)/(n+1) across the width, so two ports sit at a third
    /// and two thirds rather than hard against the corners.
    function inputPos(node, i, n) {
        if (!node)
            return Qt.point(0, 0)
        return Qt.point(node.graphX + nodeWidth * (i + 1) / (n + 1), node.graphY)
    }

    /// Centre of the output port, in graph space.
    function outputPos(node) {
        if (!node)
            return Qt.point(0, 0)
        return Qt.point(node.graphX + nodeWidth / 2, node.graphY + nodeHeight)
    }

    /// Control-point offset for an edge between p1 and p2.
    ///
    /// Scales with vertical distance so short hops stay gentle and long ones bow
    /// properly, with a floor so a zero-distance edge is still a curve.
    function curveBow(p1, p2) {
        return Math.max(28, Math.abs(p2.y - p1.y) * 0.4)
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
    function driveEnds(from, to) {
        const dx = from && to ? to.graphX - from.graphX : 0
        const stacked = Math.abs(dx) < nodeWidth
        const d1 = stacked || dx > 0 ? 1 : -1
        const d2 = stacked || dx < 0 ? 1 : -1
        return { p1: sidePos(from, d1), p2: sidePos(to, d2), d1: d1, d2: d2 }
    }

    /// Halfway down one side of a card.
    function sidePos(node, side) {
        if (!node)
            return Qt.point(0, 0)
        return Qt.point(node.graphX + (side > 0 ? nodeWidth : 0), node.graphY + nodeHeight / 2)
    }

    /// The curve's control point beside end 1 or end 2. Straight out sideways, where
    /// curveBow's are straight down.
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
    function driveLabel(from, to, width, height) {
        const mid = driveMid(driveEnds(from, to))
        const hidden = node => node
            && mid.x + width / 2 > node.graphX && mid.x - width / 2 < node.graphX + nodeWidth
            && mid.y + height / 2 > node.graphY && mid.y - height / 2 < node.graphY + nodeHeight
        if (!hidden(from) && !hidden(to))
            return mid
        return Qt.point(mid.x, Math.max(from.graphY, to.graphY) + nodeHeight + height)
    }

    /// The nearest input port that would accept an output of `outKind`, or null.
    ///
    /// Returns { nodeId, port, pos }. `excludeId` is the node being dragged FROM:
    /// a node cannot feed itself, and offering its own inputs as targets reads as a
    /// bug even though canLink would refuse.
    function hitTestInput(graph, gx, gy, outKind, excludeId) {
        let best = null
        let bestDistance = snapRadius * snapRadius

        for (let row = 0; row < graph.count; ++row) {
            const node = graph.nodeAt(row)
            if (!node || node.nodeId === excludeId)
                continue

            const ports = graph.portsFor(node.typeId)
            for (let i = 0; i < ports.length; ++i) {
                if (ports[i].accepts.indexOf(outKind) < 0)
                    continue

                const p = inputPos(node, i, ports.length)
                const dx = p.x - gx
                const dy = p.y - gy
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
