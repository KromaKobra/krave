// What floats in the air: hundreds of lights, flakes or petals, in one item.
//
// This file only hands over the settings. Where each particle is and how large is worked out in
// shaders/particles.vert, from its number and the time in the track, and what it looks like in
// shaders/particles.frag. So a frame costs a few numbers, however many there are, and the pixels
// they cover. No item for each of them, no texture, and nothing to keep in step.
//
// Nothing in here may take time of its own, as in LyricsLayerView.
import QtQuick

LayerFrame {
    id: frame

    readonly property var node: frame.layerData
    readonly property var live: frame.layerData ? frame.layerData.live : null

    /// Each has six corners in the mesh, and a mesh has room for 65535.
    readonly property int count: node ? Math.max(0, Math.min(node.count, 10000)) : 0

    // A blur wants the particles as an ordinary picture, with an alpha that says how much of them
    // there is. Otherwise they can do without the canvas-sized texture of the other layers.
    blendsItself: !(frame.layerEffects && frame.layerEffects.length > 0)

    ShaderEffect {
        // Larger than the box by as much as `push` can throw them out of it. Qt goes by an item's
        // rectangle to see what lies over what. It does not cut anything off.
        readonly property real margin: 0.5 * frame.height
                                       + Math.max(frame.box.width, frame.box.height)
                                         * Math.max(0, frame.live ? frame.live.push : 0) * 2

        x: -margin
        y: -margin
        width: frame.box.width + 2 * margin
        height: frame.box.height + 2 * margin
        visible: frame.count > 0

        mesh: GridMesh { resolution: Qt.size(1, 3 * Math.max(1, frame.count) - 1) }

        // ------------------------------------------------------ shader uniforms
        //
        // Names match particles.vert exactly; ShaderEffect binds them by name.

        property real rows: 3 * Math.max(1, frame.count) - 1
        property real seed: frame.node ? frame.node.seed : 0
        property real canvas: frame.height
        property vector2d box: Qt.vector2d(frame.box.width, frame.box.height)
        property vector2d corner: Qt.vector2d(margin, margin)
        // Never 0, which it is divided by.
        property vector2d restBox: frame.node
            ? Qt.vector2d(Math.max(frame.node.restSize.width, 0.01) * frame.width
                              / Math.max(frame.height, 1),
                          Math.max(frame.node.restSize.height, 0.01))
            : Qt.vector2d(1, 1)

        property real shape: {
            switch (frame.node ? frame.node.shape : "") {
            case "disc": return 1
            case "star": return 2
            case "petal": return 3
            default: return 0
            }
        }
        property real blend: !frame.blendsItself ? 0
                           : frame.blendMode === "add" ? 1
                           : frame.blendMode === "screen" ? 2 : 0
        property real size: frame.live ? frame.live.size : 0
        property real sizeVariation: frame.live ? frame.live.sizeVariation : 0
        property real stretch: frame.live ? frame.live.stretch : 0

        // As vectors: a `color` would arrive multiplied by its alpha.
        function straight(c: color): vector4d { return Qt.vector4d(c.r, c.g, c.b, c.a) }
        property vector4d colorA: frame.node ? straight(frame.node.colorA) : Qt.vector4d(1, 1, 1, 1)
        property vector4d colorB: frame.node ? straight(frame.node.colorB) : Qt.vector4d(1, 1, 1, 1)
        property real brightness: frame.live ? frame.live.brightness : 1
        property real twinkle: frame.live ? frame.live.twinkle : 0
        property real twinkleTurns: frame.node ? frame.node.twinkleTurns : 0

        property real flight: frame.node && frame.node.motion === "flight" ? 1 : 0
        property real travel: frame.node ? frame.node.travel : 0
        property real direction: (frame.node ? frame.node.direction : 0) * Math.PI / 180
        property real spread: (frame.node ? frame.node.spread : 0) * Math.PI / 180
        property real sway: frame.live ? frame.live.sway : 0
        property real swayTurns: frame.node ? frame.node.swayTurns : 0
        property real push: frame.live ? frame.live.push : 0
        property real depth: frame.node ? frame.node.depth : 0
        property real defocus: frame.live ? Math.max(0, frame.live.defocus) : 0
        property real sharpAt: frame.live ? frame.live.focus : 0
        property real edgeFade: frame.live ? frame.live.edgeFade : 0

        vertexShader: "qrc:/qt/qml/krave/canvas/shaders/particles.vert.qsb"
        fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/particles.frag.qsb"
    }
}
