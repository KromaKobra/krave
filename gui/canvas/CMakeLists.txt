# krave_canvas: the picture, as the QML module `krave.canvas`.
#
# The preview shows it inside the editor and the exporter renders it with no editor at
# all, so it links Qt Quick and nothing else. That is what keeps a change of theme or of
# Quilt out of people's videos: `import Quilt` in here fails tst_canvas, which has no
# Quilt to import.
qt_add_library(krave_canvas STATIC)

qt_add_qml_module(krave_canvas
    URI krave.canvas
    VERSION 1.0
    QML_FILES
        VisualizerCanvas.qml
        LayerFrame.qml
        EffectChain.qml
        BlurPass.qml
        BarLayerView.qml
        SpectrumCurve.qml
        BackgroundLayerView.qml
        TextLayerView.qml
        TextEffects.qml
        LyricsLayerView.qml
        LyricsBlur.qml
        ParticlesLayerView.qml
        ImageLayerView.qml
)

# Shaders: the blend modes on LayerFrame's `group`, the blur and the mask node, a spectrum
# drawn as one outline, a line of lyrics with its glow and shadow, a text that glitches or has
# light on it, and particles.
# Compiled to .qsb and placed alongside the QML in the module's resource tree, so both can be
# referenced by qrc path.
qt_add_shaders(krave_canvas "canvas_shaders"
    PREFIX "/qt/qml/krave/canvas"
    FILES
        shaders/blend_add.frag
        shaders/blend_screen.frag
        shaders/blur_separable.frag
        shaders/chroma_split.frag
        shaders/mask.frag
        shaders/spectrum_curve.frag
        shaders/lyrics.frag
        shaders/lyrics_blur.frag
        shaders/lyrics_focus.frag
        shaders/text_effects.frag
        shaders/particles.vert
        shaders/particles.frag
)

target_link_libraries(krave_canvas PUBLIC Qt6::Quick)
