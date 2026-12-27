// A soft copy of a line of lyrics, for a glow or a shadow to be made of.
//
// Two passes, one along each axis, neither of which is ever seen: `result` is a texture for
// lyrics.frag to read. Each asks for memory of its own, so whoever has no use for a copy should
// have none of these. See LyricsLayerView, which has them behind Loaders.
import QtQuick

Item {
    id: root

    /// The letters, as an item that is a texture.
    required property Item letters
    /// How far the blur reaches, in pixels.
    property real reach: 0

    readonly property Item result: down

    component Pass: ShaderEffect {
        required property var source
        property vector2d dir
        readonly property vector2d texSize: Qt.vector2d(Math.max(1, root.letters.width),
                                                        Math.max(1, root.letters.height))
        readonly property real reach: root.reach

        width: root.letters.width
        height: root.letters.height
        visible: false
        layer.enabled: true
        layer.smooth: true
        // Finer than the screen: a glow is several times as strong as this, and so are its steps.
        layer.format: ShaderEffectSource.RGBA16F
        fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/lyrics_blur.frag.qsb"
    }

    Pass { id: across; source: root.letters; dir: Qt.vector2d(1, 0) }
    Pass { id: down; source: across; dir: Qt.vector2d(0, 1) }
}
