// The shader passes for ONE blur or mask node, wrapped around the passes for the next.
//
// A layer can be enclosed by several of them (two on the same path is legal
// wiring), so this file recurses: level `depth` builds its own passes and
// then loads another copy of itself at `depth + 1` inside them. `hole` resolves
// to the innermost level's innermost Item, and that is where the actual content
// goes -- LayerFrame binds its canvasArea and box to it. Content therefore sits
// under every level's passes at once, innermost node applied first.
//
// Structure at each level, outermost first:
//
//   blurV   vertical half of the separable blur
//     blurH horizontal half
//       split  radial RGB separation
//         cut  only as much as there is of the mask
//           the next level, or the hole
//
// A level is one node, so it is either the first three or the last.
//
// The separable pair is nested rather than sequential because Qt Quick has no
// notion of a pass chain: `layer.enabled` renders an Item's subtree to a texture
// and hands that texture to one ShaderEffect, so a second pass is expressed as a
// second Item wrapping the first. Each enabled level costs one offscreen buffer,
// which is why every one of them is switched off when its effect is.
//
// The separation is INSIDE the blur, so the fringe it produces gets softened
// along with everything else -- which is what makes the two read as one lens
// artefact rather than as a sharp colour edge sitting on top of a blur.
//
// Sizes come from `chain.height`, not from the layer's box: every radius here is
// a fraction of the CANVAS height, so the same project renders identically at
// preview and at export resolution.
import QtQuick

Item {
    id: chain

    /// The LayerFrame this is in, which has the transforms.
    property var owner: null
    /// The blur and mask nodes enclosing this layer, outermost first -- RenderList's
    /// "layerEffects" role, passed down unchanged at every level.
    property var effects: []
    /// Which of them this level draws. The Loader below builds `depth + 1`.
    property int depth: 0

    /// The node this level belongs to, or null if the list ran out (which only
    /// happens transiently while the model is being reset).
    readonly property var node: (chain.effects && chain.depth < chain.effects.length)
                                ? chain.effects[chain.depth] : null
    readonly property bool hasInner: chain.effects
                                     && chain.depth + 1 < chain.effects.length

    /// Where content belongs: the innermost level's innermost Item. Falls back
    /// to this level's own while a nested level is still loading, and rebinds
    /// when it arrives -- which is exactly why this is a binding and not an
    /// assignment.
    readonly property Item hole: (chain.hasInner && innerLoader.item)
                                 ? innerLoader.item.hole : cut

    // A blur pass is only worth its offscreen buffer when something is actually
    // being blurred. Both the Gaussian and the chroma-only blur run in the same
    // shader, so either one switches the pair on.
    readonly property bool blurOn: chain.node?.gaussianEnabled === true
                                   || chain.node?.chromaBlurEnabled === true
    // Asked with ===, as a mask has none of these: undefined is no value for a bool.
    readonly property bool splitOn: chain.node?.chromaSplitEnabled === true
    readonly property bool cutOn: chain.node?.typeId === "mask"

    anchors.fill: parent

    Item {
        id: blurV

        anchors.fill: parent
        layer.enabled: chain.blurOn
        layer.effect: verticalBlur
    }

    // Declared outside blurV so the nesting below reads as one list rather than
    // as four levels of indentation; reparented on creation instead.
    Item {
        id: blurH

        parent: blurV
        anchors.fill: parent
        layer.enabled: chain.blurOn
        layer.effect: horizontalBlur
    }

    Item {
        id: split

        parent: blurH
        anchors.fill: parent
        layer.enabled: chain.splitOn
        layer.effect: chromaSplit
    }

    Item {
        id: cut

        parent: split
        anchors.fill: parent
        layer.enabled: chain.cutOn
        layer.effect: stencilPass
    }

    // What the mask is made of, drawn for its texture alone. A canvas like the one this layer is
    // on, so that a mask can be anything that a picture can, with its own blurs and masks. By file
    // name for the same reason as below: that canvas has layers, and they have a chain.
    Loader {
        id: stencil

        anchors.fill: parent
        active: chain.cutOn
        source: "VisualizerCanvas.qml"
        onLoaded: {
            item.canvasColor = "transparent"
            item.projectHeight = Qt.binding(() => chain.owner ? chain.owner.projectHeight : 0)
            item.layers = Qt.binding(() => chain.node?.matte ?? null)
        }
    }

    // Hidden by this and not by `visible`, which everything inside would take over from it. The
    // layers that need a texture of their own would then not have one.
    ShaderEffectSource {
        id: stencilTexture

        anchors.fill: parent
        visible: false
        sourceItem: chain.cutOn ? stencil : null
        hideSource: true
    }

    Loader {
        id: innerLoader

        parent: cut
        anchors.fill: parent
        active: chain.hasInner
        // By file name rather than by type name: a QML file cannot instantiate
        // itself directly, and a Loader is the supported way to tie the knot.
        source: "EffectChain.qml"
        onLoaded: {
            // The depth first. A level that has the list but not its depth takes
            // itself for the outermost, finds a level still to load inside it and
            // loads it on the spot -- and so does that one, until the stack is gone.
            item.depth = chain.depth + 1
            item.owner = chain.owner
            // Qt.binding, not assignment: the enclosing list is handed to the
            // delegate after construction, so a plain copy taken here would be
            // whatever the list was at load time.
            item.effects = Qt.binding(() => chain.effects)
        }
    }

    // -------------------------------------------------------------- the passes
    //
    // Ordinary Components rather than inline components, because these have to
    // read `chain` -- an inline component cannot see the ids of the document it
    // is declared in.

    Component {
        id: verticalBlur
        BlurPass {
            node: chain.node
            canvasW: chain.width
            canvasH: chain.height
            dir: Qt.vector2d(0, 1)
        }
    }

    Component {
        id: horizontalBlur
        BlurPass {
            node: chain.node
            canvasW: chain.width
            canvasH: chain.height
            dir: Qt.vector2d(1, 0)
        }
    }

    // Only one instance of each, so their uniforms are written here rather than in files
    // of their own. Names match mask.frag and chroma_split.frag exactly.
    Component {
        id: stencilPass
        ShaderEffect {
            property var stencil: stencilTexture
            property real invert: chain.node?.invert === true ? 1 : 0
            property vector2d texSize: Qt.vector2d(Math.max(chain.width, 1),
                                                   Math.max(chain.height, 1))
            property matrix4x4 moved: chain.owner ? chain.owner.matrixInside(chain.depth)
                                                  : Qt.matrix4x4()

            fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/mask.frag.qsb"
        }
    }

    Component {
        id: chromaSplit
        ShaderEffect {
            property real splitPx: chain.node
                                   ? chain.node.live.chromaSplitAmount * chain.height : 0
            property real smear: chain.node ? chain.node.live.chromaSplitSmear : 0
            property real keep: chain.node ? chain.node.live.chromaSplitKeep : 0
            property real strength: chain.node ? chain.node.live.chromaSplitStrength : 1
            property real sideways: chain.node?.chromaSplitDirection === "sideways" ? 1 : 0

            property vector2d texSize: Qt.vector2d(Math.max(chain.width, 1),
                                                   Math.max(chain.height, 1))
            property vector2d maskCentre: chain.node
                                          ? Qt.vector2d(chain.node.live.maskX, chain.node.live.maskY)
                                          : Qt.vector2d(0.5, 0.5)
            property real maskRadius: chain.node ? chain.node.live.maskRadius : 0.3
            property real maskSoft: chain.node ? chain.node.live.maskSoftness : 0.5
            property real maskInvert: chain.node && chain.node.maskInvert ? 1 : 0
            property real maskOn: chain.node && chain.node.maskEnabled ? 1 : 0

            fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/chroma_split.frag.qsb"
        }
    }
}
