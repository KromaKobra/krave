// What keeps a title from being the one still thing in the picture: a glitch that tears the line
// into slices, and a streak of light that crosses its letters. Both in one pass, because the light
// is on the letters, and a glitch has to tear it along with them.
//
// THE TEXT ITSELF STAYS WHERE IT IS and is drawn into a texture from there, with room around it
// for what jumps and glows. That costs memory and a pass, so whoever has neither effect on should
// have none of these: see TextLayerView, which has it behind a Loader.
//
// WHERE BOTH ARE comes from the node, which works it out from the time in the track. As in
// LyricsLayerView, nothing in here may take time of its own.
import QtQuick

Item {
    id: root

    /// The text to draw instead of. Hidden for as long as this is here, and as large as this.
    required property Text words
    required property var node
    /// Where on the canvas this is.
    required property point place

    readonly property var live: root.node ? root.node.live : null

    // Everything here is measured in this: a glitch as violent in a caption as in a headline.
    readonly property real em: root.words.font.pixelSize

    // The line as it is written, which is often much shorter than the box it is in.
    readonly property real lineLeft: {
        const free = root.width - root.words.contentWidth
        switch (root.words.horizontalAlignment) {
        case Text.AlignLeft: return 0
        case Text.AlignRight: return free
        default: return free / 2
        }
    }
    readonly property real lineTop: (root.height - root.words.contentHeight) / 2

    /// 0 to 1. A link can take a setting past both.
    function share(value) {
        return Math.max(0, Math.min(1, value ?? 0))
    }

    /// 0 while it is not this text's turn.
    readonly property real violence: root.node && root.node.glitchEnabled
                                     && root.node.glitchChance < root.live.glitchOften
                                     ? root.share(root.live.glitchAmount) : 0
    readonly property real split: Math.min(0.5, root.share(root.live ? root.live.glitchSplit : 0)) * root.em
    /// The furthest a slice jumps.
    readonly property real jump: 0.5 * root.em
    readonly property bool sweeps: root.node !== null && root.node.sweepEnabled
    readonly property real glowReach: root.sweeps ? 0.5 * root.em : 0
    /// Of the streak, from its middle to where nothing is left of it.
    readonly property real streakReach: Math.max(0.01, root.live ? root.live.sweepWidth : 0)
                                        * Math.max(1, root.words.contentWidth)

    /// The part of the canvas that anything is drawn in, in this item's own pixels.
    readonly property rect room: {
        // Letters lean out of their line a little.
        const lean = 0.3 * root.em
        const beside = lean + root.glowReach
                       + (root.node && root.node.glitchEnabled ? root.jump + root.split : 0)
        const over = lean + root.glowReach
        // On the canvas's own pixels, or drawing the texture would blur it by half of one.
        const x = Math.floor(root.place.x + root.lineLeft - beside) - root.place.x
        const y = Math.floor(root.place.y + root.lineTop - over) - root.place.y
        // In large steps: a size that follows the music would make another texture every frame.
        const step = size => Math.ceil((size + 1) / 64) * 64
        return Qt.rect(x, y, step(root.words.contentWidth + 2 * beside),
                       step(root.words.contentHeight + 2 * over))
    }

    ShaderEffectSource {
        id: texture

        width: root.room.width
        height: root.room.height
        sourceItem: root.words
        sourceRect: root.room
        hideSource: true
        visible: false
    }

    Loader {
        id: glow

        active: root.sweeps
        sourceComponent: LyricsBlur { letters: texture; reach: root.glowReach }
    }

    ShaderEffect {
        readonly property var source: texture
        readonly property var glowSource: glow.item ? (glow.item as LyricsBlur).result : texture
        readonly property vector2d texSize: Qt.vector2d(root.room.width, root.room.height)
        readonly property real lineTop: root.lineTop - root.room.y
        readonly property real lineHeight: Math.max(1, root.words.contentHeight)

        // Nine numbers in what a ShaderEffect can pass on, which has no arrays.
        readonly property var slices: root.node ? root.node.glitchSlices : []
        function sliceAt(index) {
            return (slices[index] ?? 0) * root.violence * root.jump
        }
        readonly property vector4d upper: Qt.vector4d(sliceAt(0), sliceAt(1), sliceAt(2), sliceAt(3))
        readonly property vector4d lower: Qt.vector4d(sliceAt(4), sliceAt(5), sliceAt(6), sliceAt(7))
        readonly property real last: sliceAt(8)
        readonly property real split: root.violence * root.split

        readonly property bool lit: root.sweeps && root.node.streak >= 0
        readonly property real streakReach: root.streakReach
        // From just before the line to just after it, so that it neither appears nor goes out.
        readonly property real streakAt: root.lineLeft - root.room.x - root.streakReach
                                         + (lit ? root.node.streak : 0)
                                           * (root.words.contentWidth + 2 * root.streakReach)
        // As four numbers, because a colour arrives multiplied by its alpha.
        readonly property color colour: root.node ? root.node.sweepColor : "white"
        readonly property vector4d streakColor: Qt.vector4d(colour.r, colour.g, colour.b,
                                                            lit ? colour.a : 0)
        readonly property real glowStrength: glow.item ? root.share(root.live.sweepGlow) : 0

        x: root.room.x
        y: root.room.y
        width: root.room.width
        height: root.room.height
        fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/text_effects.frag.qsb"
    }
}
