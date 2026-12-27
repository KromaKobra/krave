// The spectrum as one filled outline instead of a row of bars: a curve near their tops, or the
// bars themselves, round and flowing out of the ground, or with round corners along an arc.
//
// The outline itself is worked out in shaders/spectrum_curve.frag, for each pixel. This file
// tells it where the base line runs, and hands it the levels.
//
// Everything about where a bar would stand is the same as in BarLayerView, so switching
// between the two moves nothing: same base line, same lengths, same mirroring. A bar left
// out at the edge (see barActive) is at rest in a curve and among fluid bars, because an
// outline has to end somewhere. Round bars leave it out like any others.
import QtQuick

Item {
    id: curve

    /// The BarLayerView this belongs to. Null while its Loader is still making this.
    property var view: null

    readonly property var node: view ? view.layerData : null
    readonly property int count: view ? view.barCount : 1
    readonly property bool radial: view ? view.orientation === "radial" : false
    readonly property bool bent: view ? view.curved : false
    readonly property bool mirrored: view ? view.mirrorBars : false
    readonly property bool up: node ? node.growUpward : true

    // The circle a bent base line lies on: what `arced` works out over there.
    readonly property real theta: view ? Math.abs(view.arc) * Math.PI : 0
    readonly property bool dome: view ? view.arc > 0 : false
    readonly property real arcRadius: bent ? width / (2 * Math.sin(theta / 2)) : 0
    readonly property real sagitta: arcRadius * (1 - Math.cos(theta / 2))

    // And a ring: what `radial` does.
    readonly property real minSide: Math.min(width, height)
    readonly property real inner: minSide * 0.5 * (node ? node.live.innerRadius : 0.35)

    /// Pixels a bar at full level covers, in one direction.
    readonly property real extent: radial
        ? (mirrored ? Math.min(minSide * 0.5 - inner, inner) : minSide * 0.5 - inner)
        : height * (mirrored ? 0.5 : 1)

    /// The longest a bar gets, which is more than `extent` for a height above 1.
    readonly property real reach: extent
        * (node ? Math.max(1, node.live.minHeight, node.live.maxHeight) : 1)
    /// How far a round bar wider than its slot reaches past the end of the row, at its widest.
    /// `node` is asked as well: when it is deleted, `roundBars` may not have heard of it yet.
    readonly property real overhang: node && view.roundBars
        ? Math.max(0, Math.min(node.live.barWidthRatio, 2) - 1) / 2 * theta / count
          * (arcRadius + reach) : 0

    // One pixel a bar, read by the shader and never seen.
    ShaderEffectSource {
        id: levelTexture

        visible: false
        sourceItem: levelRow
        hideSource: true
        smooth: false // each level as it is: the shader does its own blending
        textureSize: Qt.size(curve.count, 1)
    }

    Row {
        id: levelRow

        Repeater {
            model: curve.count

            Rectangle {
                required property int index

                readonly property bool active: curve.view ? curve.view.barActive(index) : false
                readonly property real level: active
                    ? Math.max(0, Math.min(1, curve.view.levelAt(index))) : 0
                /// The level in 255ths, and what is left over in 255ths of one of those.
                readonly property int whole: Math.floor(level * 255)

                width: 1
                height: 1
                // Blue is whether there is a bar at all, which only round bars ask.
                color: Qt.rgba(whole / 255, level * 255 - whole, active ? 1 : 0, 1)
            }
        }
    }

    ShaderEffect {
        // Past the box, as far as a bent base line and the bars leaning out from its ends can
        // go. Bars are not clipped to it either.
        readonly property real marginX: curve.bent
                                        ? curve.reach * Math.sin(curve.theta / 2)
                                          + curve.overhang + 2 : 0
        readonly property real marginY: curve.bent
                                        ? curve.sagitta + curve.reach + curve.overhang + 2 : 0

        x: -marginX
        y: -marginY
        width: curve.width + 2 * marginX
        height: curve.height + 2 * marginY
        visible: curve.view ? curve.view.hasBands : false

        // ------------------------------------------------------ shader uniforms
        //
        // Names match spectrum_curve.frag exactly; ShaderEffect binds them by name.

        property var levels: levelTexture
        property vector2d areaSize: Qt.vector2d(width, height)
        property vector2d margin: Qt.vector2d(marginX, marginY)

        readonly property real baseY: curve.mirrored && !curve.bent ? curve.height / 2
                                    : curve.up ? curve.height : 0
        property real form: curve.radial ? 2 : curve.bent ? 1 : 0
        property real side: curve.radial || curve.dome ? -1 : 1
        property vector2d centre: curve.radial
            ? Qt.vector2d(curve.width / 2, curve.height / 2)
            : Qt.vector2d(curve.width / 2,
                          curve.bent ? baseY - side * (curve.arcRadius - curve.sagitta) : baseY)
        property real radius: curve.radial ? Math.max(1, curve.inner) : curve.arcRadius
        property real span: curve.radial ? 2 * Math.PI : curve.bent ? curve.theta
                                                                    : Math.max(curve.width, 1)
        // Away from the centre of a bend when the bow and the growth agree.
        property real grow: curve.radial ? 1
                          : curve.bent ? (curve.dome === curve.up ? 1 : -1)
                                       : (curve.up ? -1 : 1)
        property real mirrored: curve.mirrored ? 1 : 0

        property real restLength: curve.node ? curve.node.live.minHeight * curve.extent : 0
        property real fullLength: curve.node ? curve.node.live.maxHeight * curve.extent : 0
        property real barCount: curve.count

        // As vectors: a `color` would arrive multiplied by its alpha.
        function straight(c: color): vector4d { return Qt.vector4d(c.r, c.g, c.b, c.a) }
        property vector4d colorA: curve.node ? straight(curve.node.colorA) : Qt.vector4d(1, 1, 1, 1)
        property vector4d colorB: curve.node ? straight(curve.node.colorB) : Qt.vector4d(1, 1, 1, 1)
        property real colorKind: !curve.node || curve.node.colorMode === "solid" ? 0
                               : curve.node.colorMode === "spectrum" ? 2 : 1
        property real brighten: curve.node ? curve.node.live.reactiveBrightness : 0

        property real fluid: curve.node && curve.node.shape === "fluid" ? 1 : 0
        property real barWidth: curve.node ? curve.node.live.barWidthRatio : 1
        property real melt: curve.node ? curve.node.live.melt : 0

        property real rounded: curve.view && curve.view.roundBars ? 1 : 0
        property real corner: curve.view ? curve.view.cornerRadius : 0

        fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/spectrum_curve.frag.qsb"
    }
}
