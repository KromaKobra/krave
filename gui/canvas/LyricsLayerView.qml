// The line of the song that is being sung.
//
// WHERE THE LETTERS GO is worked out by a TextEdit that nobody sees, at 100 px whatever the size of
// the canvas, and scaled from there. So a line goes on in another row after the same word in the
// preview and in a 4K export, and one whose size follows the music does not jump from one whole
// pixel to the next. A TextEdit and not a Text, because it can say where in the line a letter is:
// that is how a word on its own ends up exactly where it is in the line.
//
// HOW IT IS DRAWN is in shaders/lyrics.frag: the letters go into a texture, two soft copies of it
// become the glow and the shadow, and one shader puts the three together.
//
// WHAT IS ON SCREEN comes from the node, which works it out from the time in the track. Nothing in
// here may take time of its own: no animation, which a seek would start in the middle, and no
// Qt.callLater, which has yet to run when an export draws the frame.
import QtQuick

LayerFrame {
    id: frame

    readonly property var live: frame.layerData ? frame.layerData.live : null
    readonly property bool wraps: frame.layerData !== null && frame.layerData.tooLong === "wrap"

    /// The font size of the hidden text.
    readonly property int laidOutAt: 100
    /// Between two letters, in its pixels.
    readonly property real spacing: (frame.live ? frame.live.letterSpacing : 0) * frame.laidOutAt
    /// Canvas pixels to one of the hidden text's, before the line is fitted into its box.
    readonly property real asked: Math.max(1, (frame.live ? frame.live.fontScale : 0.05) * frame.height)
                                  / frame.laidOutAt
    /// And after. Two rows are a line with its translation and have to fit in height as well. One
    /// row may be as tall as somebody asks, like a Text.
    readonly property real fitted: {
        if (frame.wraps)
            return frame.asked
        const across = frame.box.width / Math.max(1, measure.implicitWidth)
        const down = measure.lineCount > 1 ? frame.box.height / Math.max(1, measure.contentHeight)
                                           : frame.asked
        return Math.min(frame.asked, across, down)
    }

    /// What there is to draw, as [{ piece, text, at }]: every piece of the line, and one that a row
    /// ends in the middle of as a part for each row. Those are a word longer than the box, and any
    /// text that is written without spaces.
    ///
    /// As a text, and so another one only when it breaks elsewhere. A list would be new with every
    /// step of a size that follows the music, and a Repeater starts over for a new list.
    readonly property string parts: {
        // A place is asked for by calling a function, which a binding does not notice. So here is
        // everything that moves one.
        const depends = [measure.text, measure.font, measure.width, measure.wrapMode]
        const pieces = frame.layerData ? frame.layerData.pieces : []
        // On the way from one line to the next, the pieces can be here before the text is.
        if (measure.text !== (frame.layerData ? frame.layerData.line : ""))
            return "[]"
        const parts = []
        pieces.forEach((piece, index) => {
            let from = 0
            const rowOf = at => measure.positionToRectangle(piece.at + at).y
            const add = to => parts.push({ piece: index, text: piece.text.slice(from, to),
                                           at: piece.at + from })
            // The line in one piece has its rows arranged by the Text that draws it.
            for (let to = 1; frame.wraps && piece.text !== measure.text && to < piece.text.length; ++to) {
                if (rowOf(to) !== rowOf(from)) {
                    add(to)
                    from = to
                }
            }
            add(piece.text.length)
        })
        return JSON.stringify(parts)
    }

    /// Where each of the parts is, in the hidden text's pixels. The middle is that of the piece it
    /// is of, from the same corner as the part.
    readonly property var places: {
        const depends = [measure.font, measure.width, measure.contentWidth, measure.contentHeight,
                         measure.horizontalAlignment, measure.wrapMode]
        const parts = JSON.parse(frame.parts)
        // And here the text can be before the parts are.
        if (parts.some(part => measure.text.substr(part.at, part.text.length) !== part.text))
            return []
        const places = parts.map(part => {
            if (part.text === measure.text)
                return { x: 0, y: 0, width: measure.width, height: measure.contentHeight }
            const start = measure.positionToRectangle(part.at)
            const end = measure.positionToRectangle(part.at + part.text.length)
            // The place after the last letter of a row is the start of the next one.
            const ends = end.y !== start.y
            const width = ends ? metrics.advanceWidth(part.text) : Math.abs(end.x - start.x)
            // Text that runs to the left begins at its right end.
            const back = ends ? /[\u0590-\u08ff\ufb1d-\ufdff\ufe70-\ufefc]/.test(part.text)
                              : end.x < start.x
            return { x: back ? start.x - width : start.x, y: start.y,
                     width: width, height: start.height }
        })
        return places.map((place, index) => {
            if (parts[index].text === measure.text) {
                // That of the letters, wherever in the box they are.
                return Object.assign({ middle: (measure.width - measure.contentWidth) * frame.side
                                               + measure.contentWidth / 2,
                                       centre: place.height / 2 }, place)
            }
            const all = places.filter((_, other) => parts[other].piece === parts[index].piece)
            const left = Math.min(...all.map(part => part.x))
            const right = Math.max(...all.map(part => part.x + part.width))
            const top = all[0].y
            const bottom = all[all.length - 1].y + all[all.length - 1].height
            return Object.assign({ middle: (left + right) / 2 - place.x,
                                   centre: (top + bottom) / 2 - place.y }, place)
        })
    }

    FontMetrics {
        id: metrics
        font: measure.font
    }

    /// What the letters of each row stand on, as { the row's y: how far under it }.
    ///
    /// A row with letters of two fonts, one of them for what the other does not have, is as high
    /// as the higher of the two. A piece of it with nothing from that one is not, and would sit
    /// above the rest.
    readonly property var ground: {
        const rows = {}
        for (let i = 0; frame.made > 0 && i < pieces.count; ++i) {
            const piece = pieces.itemAt(i)
            if (piece && !piece.whole)
                rows[piece.place.y] = Math.max(rows[piece.place.y] ?? 0, piece.ascent)
        }
        return rows
    }
    /// Counts the lines whose pieces are all there, for the binding above to notice.
    property int made: 0

    /// 0 has the line at the left of the box, 1 at the right.
    readonly property real side: measure.horizontalAlignment === TextEdit.AlignLeft ? 0
                               : measure.horizontalAlignment === TextEdit.AlignRight ? 1 : 0.5

    readonly property bool leaving: frame.layerData !== null && frame.layerData.leaving
    readonly property var comingOn: frame.motion("in")
    readonly property var goingOff: frame.motion("out")
    /// Where a piece that is away is, and what it is like there.
    readonly property var away: frame.leaving ? frame.goingOff : frame.comingOn

    /// The settings of one of the two ways, in pixels.
    function motion(way) {
        const node = frame.layerData
        if (!node)
            return { fade: true, x: 0, y: 0, zoom: 1, turn: 0, blur: 0 }
        return {
            fade: node[way + "Fade"],
            x: node[way + "SlideX"] * frame.width,
            y: node[way + "SlideY"] * frame.height,
            zoom: Math.max(0, node[way + "Zoom"]),
            turn: node[way + "Turn"],
            blur: 1.5 * Math.max(0, node[way + "Blur"]) * frame.height
        }
    }

    /// How far a piece can get out of its place on each side, in pixels: { left, right, up, down }.
    function strayed(motion) {
        // The largest piece. Whatever it is, it turns and grows about its own middle.
        let across = 0
        let down = 0
        for (const place of frame.places) {
            across = Math.max(across, place.middle, place.width - place.middle)
            down = Math.max(down, place.centre, place.height - place.centre)
        }
        across *= frame.fitted
        down *= frame.fitted
        // An overshoot goes a tenth past the place, on the other side of it.
        const past = 0.11
        const zoom = Math.max(motion.zoom, 1, 1 + past * (1 - motion.zoom))
        const turned = Math.sin(Math.min(90, Math.abs(motion.turn)) * Math.PI / 180)
        const wider = zoom * (across + down * turned) - across + motion.blur
        const taller = zoom * (down + across * turned) - down + motion.blur
        // Further away than the canvas is large, there is nothing to see of it.
        const far = (distance, most) => Math.min(Math.max(distance, -past * distance), most)
        return {
            left: wider + far(-motion.x, frame.width), right: wider + far(motion.x, frame.width),
            up: taller + far(-motion.y, frame.height), down: taller + far(motion.y, frame.height)
        }
    }

    TextEdit {
        id: measure

        visible: false
        readOnly: true
        textFormat: TextEdit.PlainText
        padding: 0
        textMargin: 0
        text: frame.layerData ? frame.layerData.line : ""
        width: frame.wraps ? frame.box.width / frame.asked : implicitWidth
        wrapMode: frame.wraps ? TextEdit.Wrap : TextEdit.NoWrap
        horizontalAlignment: {
            switch (frame.layerData ? frame.layerData.alignment : "") {
            case "left": return TextEdit.AlignLeft
            case "right": return TextEdit.AlignRight
            default: return TextEdit.AlignHCenter
            }
        }

        font.pixelSize: frame.laidOutAt
        // An empty family is not the desktop's font. See TextLayerView.
        font.family: frame.layerData && frame.layerData.fontFamily !== ""
                     ? frame.layerData.fontFamily : Qt.application.font.family
        font.weight: frame.layerData ? frame.layerData.fontWeight : Font.Bold
        font.italic: frame.layerData ? frame.layerData.italic : false
        font.letterSpacing: frame.spacing
    }

    /// A line in one piece fades by the opacity of all of it, and then the letters and the soft
    /// copies of them stay as they are for as long as it takes.
    readonly property bool fadesAsOne: pieces.count === 1

    // How far a glow and a shadow reach, in pixels. The size is where they have become faint, and
    // this is where nothing is left of them.
    readonly property real glowReach: frame.layerData && frame.layerData.glowEnabled
                                      ? 1.5 * frame.live.glowSize * frame.height : 0
    readonly property real shadowReach: frame.layerData && frame.layerData.shadowEnabled
                                        ? 1.5 * frame.live.shadowSize * frame.height : 0
    readonly property real shadowX: frame.layerData && frame.layerData.shadowEnabled
                                    ? frame.live.shadowX * frame.height : 0
    readonly property real shadowY: frame.layerData && frame.layerData.shadowEnabled
                                    ? frame.live.shadowY * frame.height : 0

    /// The part of the canvas that anything is drawn in, in the box's own pixels: the box, or the
    /// line where that is taller, and room around it for whatever reaches out. No more of that than
    /// the size of the canvas on each side: there is nothing to see any further out, and a texture
    /// can only be so large.
    readonly property rect room: {
        const tall = Math.max(frame.box.height, measure.contentHeight * frame.fitted)
        // Letters lean out of their line a little.
        const lean = 0.3 * frame.laidOutAt * frame.fitted
        const around = Math.max(lean, lean + frame.glowReach)
        // For both ways at once, so that it stays the same for as long as the line is on.
        const on = frame.strayed(frame.comingOn)
        const off = frame.strayed(frame.goingOff)
        const left = Math.min(frame.width, Math.max(on.left, off.left)
                              + Math.max(around, lean + frame.shadowReach - frame.shadowX))
        const right = Math.min(frame.width, Math.max(on.right, off.right)
                               + Math.max(around, lean + frame.shadowReach + frame.shadowX))
        const up = Math.min(frame.height, Math.max(on.up, off.up)
                            + Math.max(around, lean + frame.shadowReach - frame.shadowY))
        const down = Math.min(frame.height, Math.max(on.down, off.down)
                              + Math.max(around, lean + frame.shadowReach + frame.shadowY))
        // On the canvas's own pixels, or drawing the texture would blur it by half of one.
        const x = Math.floor(frame.box.x - left) - frame.box.x
        const y = Math.floor(frame.box.y + (frame.box.height - tall) / 2 - up) - frame.box.y
        // In large steps, because a texture of another size is another texture, and a size that
        // follows the music would make one every frame.
        const step = size => Math.ceil((size + 1) / 64) * 64
        return Qt.rect(x, y, step(left + frame.box.width + right), step(up + tall + down))
    }

    // The letters, for the shader at the end. In colours that are not colours: see lyrics.frag.
    Item {
        id: written

        x: frame.room.x
        y: frame.room.y
        width: frame.room.width
        height: frame.room.height

        Item {
            id: line

            // There is a space after the last letter too, which counts as part of the line's width.
            x: (frame.box.width - (measure.width - frame.spacing) * frame.fitted) * frame.side
               - written.x
            y: (frame.box.height - measure.contentHeight * frame.fitted) / 2 - written.y

            Repeater {
                id: pieces

                model: JSON.parse(frame.parts)
                onItemAdded: index => {
                    if (index === pieces.count - 1)
                        ++frame.made
                }

                Item {
                    id: piece

                    required property var modelData
                    required property int index
                    readonly property var place: frame.places[piece.index]
                                                 ?? { x: 0, y: 0, width: 0, height: 0,
                                                      middle: 0, centre: 0 }
                    /// How far on it is, and how far it has to go: less than nothing when it is past its place.
                    readonly property real amount: frame.layerData?.amounts[piece.modelData.piece] ?? 0
                    readonly property real toGo: 1 - piece.amount
                    /// One that has not begun is not there, whether it fades or not. That is what
                    /// writes a line letter by letter.
                    readonly property real strength: piece.amount <= 0 ? 0
                                                   : frame.away.fade ? Math.min(1, piece.amount) : 1
                    /// The line in one piece, which can have several rows to arrange.
                    readonly property bool whole: piece.modelData.text === measure.text
                    /// Is there something in it that may come with colours of its own? Those
                    /// cannot say how far on they are, so then its opacity does. The notes ♩ to ♯
                    /// are in the middle of that range and are always letters.
                    readonly property bool pictured: /[\u2300-\u23ff\u25a0-\u2668\u2670-\u27bf\u2b00-\u2bff\ufe0f\u{1f000}-\u{1faff}]/u
                                                         .test(piece.modelData.text)
                    readonly property alias ascent: text.baselineOffset
                    readonly property real lower: piece.whole
                                                  ? 0 : (frame.ground[piece.place.y] ?? piece.ascent)
                                                        - piece.ascent
                    /// Room around it for its blur, the same however far on it is.
                    readonly property real pad: Math.ceil(frame.away.blur)
                    readonly property real blur: frame.away.blur * Math.max(0, piece.toGo)

                    x: piece.place.x * frame.fitted - piece.pad
                    y: (piece.place.y + piece.lower) * frame.fitted - piece.pad
                    width: piece.place.width * frame.fitted + 2 * piece.pad
                    height: piece.place.height * frame.fitted + 2 * piece.pad
                    visible: piece.strength > 0
                    opacity: piece.pictured && !frame.fadesAsOne ? piece.strength : 1

                    // Not while it is in its place, where it would be drawn between two pixels of
                    // its own texture and lose its edge.
                    layer.enabled: piece.blur > 0
                    layer.smooth: true
                    layer.mipmap: true
                    layer.effect: ShaderEffect {
                        readonly property vector2d texSize: Qt.vector2d(piece.width, piece.height)
                        readonly property real reach: piece.blur
                        fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/lyrics_focus.frag.qsb"
                    }

                    transform: [
                        Scale {
                            origin.x: turn.origin.x
                            origin.y: turn.origin.y
                            xScale: Math.max(0, 1 + (frame.away.zoom - 1) * piece.toGo)
                            yScale: xScale
                        },
                        Rotation {
                            id: turn
                            origin.x: piece.pad + piece.place.middle * frame.fitted
                            origin.y: piece.pad + piece.place.centre * frame.fitted
                            angle: frame.away.turn * piece.toGo
                        },
                        Translate {
                            x: frame.away.x * piece.toGo
                            y: frame.away.y * piece.toGo
                        }
                    ]

                    Text {
                        id: text
                        x: piece.pad
                        y: piece.pad
                        width: piece.whole ? measure.width : implicitWidth
                        scale: frame.fitted
                        transformOrigin: Item.TopLeft

                        text: piece.modelData.text
                        textFormat: Text.PlainText
                        font: measure.font
                        wrapMode: piece.whole && frame.wraps ? Text.Wrap : Text.NoWrap
                        horizontalAlignment: piece.whole ? measure.horizontalAlignment : Text.AlignLeft
                        // As sharp when it is scaled as when it is not. The usual way of drawing
                        // text may also smooth its edges in colour, which would mean something here.
                        renderType: Text.CurveRendering
                        color: Qt.rgba(piece.pictured || frame.fadesAsOne ? 1 : piece.strength, 0, 1, 1)
                    }
                }
            }
        }
    }

    // Hidden by this and not by `visible`: inside an item that is not visible, a piece that hides
    // for a moment stays hidden, and one that is out of focus is never drawn.
    ShaderEffectSource {
        id: texture

        width: written.width
        height: written.height
        sourceItem: written
        hideSource: true
        visible: false
    }

    Loader {
        id: glow

        active: frame.layerData !== null && frame.layerData.glowEnabled
        sourceComponent: LyricsBlur { letters: texture; reach: frame.glowReach }
    }

    Loader {
        id: shadow

        active: frame.layerData !== null && frame.layerData.shadowEnabled
        sourceComponent: LyricsBlur { letters: texture; reach: frame.shadowReach }
    }

    ShaderEffect {
        readonly property var source: texture
        readonly property var glowSource: glow.item ? (glow.item as LyricsBlur).result : null
        readonly property var shadowSource: shadow.item ? (shadow.item as LyricsBlur).result : null
        readonly property color color: frame.layerData ? frame.layerData.color : "white"
        readonly property color glowColor: frame.layerData ? frame.layerData.glowColor : "white"
        readonly property color shadowColor: frame.layerData ? frame.layerData.shadowColor : "black"
        readonly property real glowStrength: glow.item ? frame.live.glowStrength : 0
        // Dark enough for letters this thin. Any lighter and its colour has an alpha for that.
        readonly property real shadowStrength: shadow.item ? 1.6 : 0
        readonly property vector2d shadowOffset: Qt.vector2d(frame.shadowX / written.width,
                                                             frame.shadowY / written.height)

        x: written.x
        y: written.y
        width: written.width
        height: written.height
        visible: pieces.count > 0
        opacity: frame.fadesAsOne ? (pieces.itemAt(0)?.strength ?? 0) : 1
        fragmentShader: "qrc:/qt/qml/krave/canvas/shaders/lyrics.frag.qsb"
    }
}
