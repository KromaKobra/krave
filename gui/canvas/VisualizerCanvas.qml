// The visualizer itself.
//
// This one file is instantiated TWICE: once inside the main window for live
// preview, and once inside the offscreen export window at full output resolution.
// (And once more inside either for each layer that is masked, to draw the mask.)
// Nothing in here knows or cares which one it is -- it just renders the draw list
// at whatever size it has been given. That is what keeps the exported video
// identical to what the user previewed.
//
// All geometry is normalized (0..1), so the same project renders correctly at
// 640x360 preview and 3840x2160 export. The one setting in pixels, a corner radius, is
// scaled by `pixelScale` for the same reason.
import QtQuick

Item {
    id: root

    /// The RenderList to draw: the visual nodes reaching the graph's Output,
    /// flattened, furthest back first. Index 0 is the bottom of the stack.
    property var layers: null
    property color canvasColor: "#0b0b12"

    /// The height of the project's canvas, which a setting in pixels is in pixels of. 0: this
    /// item's own.
    property real projectHeight: 0
    /// How many pixels here one of the project's is.
    readonly property real pixelScale: projectHeight > 0 ? height / projectHeight : 1

    /// The item that row `row` of the list is drawn in: the canvas's size, with everything
    /// about it included, or null.
    ///
    /// For somebody who wants a texture of that element alone. A hidden one has this too, and
    /// can be a texture just the same.
    function layerItem(row: int): Item {
        return stack.itemAt(row)
    }

    Rectangle {
        anchors.fill: parent
        color: root.canvasColor
    }

    Repeater {
        id: stack

        model: root.layers

        delegate: Loader {
            id: layerLoader

            // The role is "layerObject" rather than "layer" because QQuickItem
            // declares a FINAL `layer` property that a delegate cannot shadow.
            required property var layerObject
            /// The transform nodes enclosing this layer, outermost first.
            required property var layerTransforms
            /// The blur and mask nodes enclosing this layer, outermost first.
            required property var layerEffects
            /// For each of those, how many of the transforms it is under itself.
            required property var layerEffectDepths
            required property int index

            anchors.fill: parent
            // Here, on the outermost item, and not on something inside the layer: a texture of
            // an item leaves out the item's own visibility and nothing else.
            visible: layerObject !== null && layerObject.layerVisible
            // Repeater emits in model order and index 0 must be furthest back.
            z: index
            active: layerObject !== null

            sourceComponent: {
                if (!layerObject)
                    return null
                switch (layerObject.typeId) {
                case "spectrum": return barsComponent
                case "background": return backgroundComponent
                case "text": return textComponent
                case "lyrics": return lyricsComponent
                case "particles": return particlesComponent
                case "image": return imageComponent
                // Only visual nodes reach a RenderList at all, so there is
                // nothing here for audio, separator, merge, transform, blur, mask
                // or output.
                default: return null
                }
            }

            onLoaded: {
                item.layerData = layerLoader.layerObject
                item.layerTransforms = layerLoader.layerTransforms
                item.projectHeight = Qt.binding(() => root.projectHeight)
                item.layerEffectDepths = layerLoader.layerEffectDepths
                item.layerEffects = layerLoader.layerEffects
            }
        }
    }

    Component {
        id: barsComponent
        BarLayerView { pixelScale: root.pixelScale }
    }

    Component {
        id: backgroundComponent
        BackgroundLayerView {}
    }

    Component {
        id: textComponent
        TextLayerView {}
    }

    Component {
        id: lyricsComponent
        LyricsLayerView {}
    }

    Component {
        id: particlesComponent
        ParticlesLayerView {}
    }

    Component {
        id: imageComponent
        ImageLayerView {}
    }
}
