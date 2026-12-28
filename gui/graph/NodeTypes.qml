pragma Singleton

import QtQuick

// One place that knows what each node type is called and what it looks like.
//
// PRESENTATION ONLY. Which ports a type has, what they accept, whether it can be
// created and whether it draws all live in the C++ port table (NodePorts.h) --
// because the flatten, cycle detection, the deletion cascade and link validation
// all read that and all have to run headless in the tests.
//
// So the add menu's model is nodeGraph.creatableTypes(), and this file is what
// turns a typeId from it into an icon, a title and a blurb. `icon` is the name of a glyph,
// for Quilt's `Icon`; the ones that are Krave's own are drawn in theme/Glyphs.js.
QtObject {
    readonly property var all: [
        {
            typeId: "output",
            title: qsTr("Output"),
            label: qsTr("output"),
            icon: "output",
            hint: qsTr("What gets rendered: whatever reaches this node's input")
        },
        {
            typeId: "audio",
            title: qsTr("Audio"),
            label: qsTr("source"),
            icon: "waveform",
            hint: qsTr("The track itself, as one band covering the whole spectrum")
        },
        {
            typeId: "separator",
            title: qsTr("Separator"),
            label: qsTr("analysis"),
            icon: "separator",
            hint: qsTr("Splits the audio it is given into frequency bands")
        },
        {
            typeId: "spectrum",
            title: qsTr("Spectrum"),
            label: qsTr("spectrum"),
            icon: "bars",
            hint: qsTr("Draws the bands a separator produces")
        },
        {
            typeId: "text",
            title: qsTr("Text"),
            label: qsTr("text"),
            icon: "text",
            hint: qsTr("A title, artist name or any static caption")
        },
        {
            typeId: "lyrics",
            title: qsTr("Lyrics"),
            label: qsTr("lyrics"),
            icon: "lyrics",
            hint: qsTr("The words of the song, each line while it is sung")
        },
        {
            typeId: "particles",
            title: qsTr("Particles"),
            label: qsTr("particles"),
            icon: "particles",
            hint: qsTr("Dust, snow, petals or lights that float through the picture")
        },
        {
            typeId: "background",
            title: qsTr("Background"),
            label: qsTr("background"),
            icon: "fill",
            hint: qsTr("A flat colour behind everything")
        },
        {
            typeId: "image",
            title: qsTr("Image"),
            label: qsTr("image"),
            icon: "image",
            hint: qsTr("A picture from a file, cropped how you like")
        },
        {
            typeId: "merge",
            title: qsTr("Merge"),
            label: qsTr("merge"),
            icon: "merge",
            hint: qsTr("Stacks two arms of the graph: background behind, "
                       + "foreground in front")
        },
        {
            typeId: "transform",
            title: qsTr("Transform"),
            label: qsTr("transform"),
            icon: "transform",
            hint: qsTr("Moves, scales and rotates everything feeding it as one "
                       + "unit")
        },
        {
            typeId: "blur",
            title: qsTr("Blur"),
            label: qsTr("blur"),
            icon: "blur",
            hint: qsTr("Softens and colour-fringes everything feeding it, "
                       + "optionally only inside or outside a circle")
        },
        {
            typeId: "mask",
            title: qsTr("Mask"),
            label: qsTr("mask"),
            icon: "mask",
            hint: qsTr("Shows what feeds it only where a second picture is, "
                       + "which is not seen itself")
        }
    ]

    // What each setting that can be linked to audio is called, for the label on a dashed
    // line: there is no inspector row there to ask. Worded as the rows are, which
    // tst_ui::everyDrivableSettingOffersALink holds them to.
    readonly property var settings: ({
        layerOpacity: qsTr("Opacity"),
        posX: qsTr("Centre X"),
        posY: qsTr("Centre Y"),
        sizeW: qsTr("Width"),
        sizeH: qsTr("Height"),
        layerRotation: qsTr("Rotation"),
        wiggleX: qsTr("Wiggle X"),
        wiggleY: qsTr("Wiggle Y"),
        wiggleRotation: qsTr("Wiggle rotation"),
        barWidthRatio: qsTr("Bar width"),
        melt: qsTr("Melt"),
        cornerRadius: qsTr("Corner radius"),
        minHeight: qsTr("Min height"),
        maxHeight: qsTr("Max height"),
        innerRadius: qsTr("Inner radius"),
        arc: qsTr("Arc"),
        reactiveBrightness: qsTr("Reactive brightness"),
        fontScale: qsTr("Font size"),
        glitchAmount: qsTr("Glitch amount"),
        glitchOften: qsTr("How often"),
        glitchSplit: qsTr("Colour split"),
        sweepWidth: qsTr("Streak width"),
        sweepGlow: qsTr("Streak glow"),
        letterSpacing: qsTr("Letter spacing"),
        glowSize: qsTr("Glow size"),
        glowStrength: qsTr("Glow strength"),
        shadowSize: qsTr("Shadow size"),
        shadowX: qsTr("Shadow X"),
        shadowY: qsTr("Shadow Y"),
        size: qsTr("Size"),
        sizeVariation: qsTr("Size variation"),
        stretch: qsTr("Stretch"),
        brightness: qsTr("Brightness"),
        twinkle: qsTr("Twinkle"),
        sway: qsTr("Sway"),
        push: qsTr("Push"),
        defocus: qsTr("Out of focus"),
        focus: qsTr("Focus"),
        edgeFade: qsTr("Edge fade"),
        cropX: qsTr("Left"),
        cropY: qsTr("Top"),
        cropW: qsTr("Width"),
        cropH: qsTr("Height"),
        offsetX: qsTr("Offset X"),
        offsetY: qsTr("Offset Y"),
        scale: qsTr("Scale"),
        scaleX: qsTr("Scale X"),
        scaleY: qsTr("Scale Y"),
        rotation: qsTr("Rotation"),
        pivotX: qsTr("Pivot X"),
        pivotY: qsTr("Pivot Y"),
        gaussianAmount: qsTr("Radius"),
        chromaBlurAmount: qsTr("Chroma radius"),
        chromaSplitAmount: qsTr("Separation"),
        chromaSplitSmear: qsTr("Smear"),
        chromaSplitKeep: qsTr("Keep colour"),
        chromaSplitStrength: qsTr("Strength"),
        maskX: qsTr("Centre X"),
        maskY: qsTr("Centre Y"),
        maskRadius: qsTr("Radius"),
        maskSoftness: qsTr("Soft edge")
    })

    function settingLabel(setting) {
        return settings[setting] ?? ""
    }

    function entry(typeId) {
        for (let i = 0; i < all.length; ++i) {
            if (all[i].typeId === typeId)
                return all[i]
        }
        return null
    }

    function icon(typeId) {
        const e = entry(typeId)
        return e ? e.icon : "nodes"
    }

    function label(typeId) {
        const e = entry(typeId)
        return e ? e.label : typeId
    }

    function title(typeId) {
        const e = entry(typeId)
        return e ? e.title : typeId
    }

    function hint(typeId) {
        const e = entry(typeId)
        return e ? e.hint : ""
    }
}
