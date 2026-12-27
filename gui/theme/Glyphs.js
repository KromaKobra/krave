.pragma library

// Krave's own glyphs, for the theme's `type.icons`. `Icon { name: "separator" }` draws one
// anywhere in the app.
//
// Only what Quilt does not have. It ships close, plus, check, trash, eye, warning, info
// and some forty more, and those are used as they are.
//
// SVG on a 24 x 24 grid (KraveTheme sets `iconGrid`): plain path data is stroked, and
// markup says `fill` where a shape is solid. Drawn in whatever colour the Icon has, which
// is how the accent gets used here: as a line, not a fill.

function solid(path) {
    return '<path d="' + path + '" fill="currentColor" stroke="none"/>'
}

var all = {
    // -------------------------------------------------------------- transport
    // Three of these redraw Quilt's outlined ones: a transport reads as a transport
    // when it is solid.
    "play": solid("M8 5.2 L18.5 12 L8 18.8 Z"),
    "pause": solid("M8.4 5.5 H11 V18.5 H8.4 Z M13 5.5 H15.6 V18.5 H13 Z"),
    "stop": solid("M7 7 H17 V17 H7 Z"),
    "skip-back": solid("M7 6 H8.8 V18 H7 Z M17.5 6 L10 12 L17.5 18 Z"),
    "speaker": "M4.6 9.4 H8.2 L12.6 5.4 V18.6 L8.2 14.6 H4.6 Z M15.6 9.6 A4.2 4.2 0 0 1 15.6 14.4 M18.2 7.3 A7.8 7.8 0 0 1 18.2 16.7",
    "speaker-mute": "M4.6 9.4 H8.2 L12.6 5.4 V18.6 L8.2 14.6 H4.6 Z M16 9.8 L20.6 14.2 M20.6 9.8 L16 14.2",

    // ------------------------------------------------------------------ files
    "import": "M12 15.4 V4.6 M8.2 8.4 L12 4.6 L15.8 8.4 M5 15.6 V18.4 A2 2 0 0 0 7 20.4 H17 A2 2 0 0 0 19 18.4 V15.6",
    "export": "M12 4.6 V15.4 M8.2 11.6 L12 15.4 L15.8 11.6 M5 15.6 V18.4 A2 2 0 0 0 7 20.4 H17 A2 2 0 0 0 19 18.4 V15.6",

    // ------------------------------------------------------------- the canvas
    "frame-corners": "M4.4 8.6 V4.4 H8.6 M15.4 4.4 H19.6 V8.6 M19.6 15.4 V19.6 H15.4 M8.6 19.6 H4.4 V15.4",

    // -------------------------------------------------------------- the graph
    // Two boxes feeding a third: the graph itself, and any type without its own.
    "nodes": "M4.5 4 H10 V8.5 H4.5 Z M14 4 H19.5 V8.5 H14 Z M9.2 15.5 H14.8 V20 H9.2 Z M7.2 8.5 V12 H16.8 V8.5 M12 12 V15.5",

    // A card that is a name, one with a picture beside the name, and one with it on top.
    "look-names": "M3 8 H21 V16 H3 Z M7 12 H17",
    "look-small": "M3 7 H21 V17 H3 Z M11 7 V17 M14 12 H18",
    "look-big": "M4 3.5 H20 V20.5 H4 Z M4 14.5 H20 M9 17.5 H15",

    // ------------------------------------------------------------- node types
    // A screen on a stand: the one node whose input is what gets rendered.
    "output": "M3.8 5 H20.2 V16.5 H3.8 Z M9 20 H15 M12 16.5 V20",
    "waveform": "M4 10 V14 M8 6.6 V17.4 M12 4 V20 M16 6.6 V17.4 M20 10 V14",
    // One stream fanning into three: the separator splits audio into bands.
    "separator": "M3.5 12 H8.5 M8.5 12 C11.5 12 11.5 6.5 14.5 6.5 H20.5 M8.5 12 H20.5 M8.5 12 C11.5 12 11.5 17.5 14.5 17.5 H20.5",
    "bars": "M5.5 13 V19 M9.5 8.4 V19 M13.5 5 V19 M17.5 10.6 V19",
    "text": "M5.6 6.6 V4.8 H18.4 V6.6 M12 4.8 V19.2 M9 19.2 H15",
    // A line of words that is sung: a note, and the words beside and under it.
    "lyrics": "M9.4 15.6 A2.3 2.3 0 1 1 4.8 15.6 A2.3 2.3 0 1 1 9.4 15.6 Z M9.4 15.6 V5 L13.2 6.6 M16 9 H20.2 M13.4 13 H20.2 M13.4 17 H18",
    // A light with four rays, and two that are further away.
    "particles": "M9.6 4.6 C10.2 9 11.6 10.4 16 11 C11.6 11.6 10.2 13 9.6 17.4 C9 13 7.6 11.6 3.2 11 C7.6 10.4 9 9 9.6 4.6 Z M18.4 4 V7.2 M16.8 5.6 H20 M17.6 16.6 V20.4 M15.7 18.5 H19.5",
    // A plain swatch: the Background node is a flat colour and nothing else.
    "fill": "M4.4 4.4 H19.6 V19.6 H4.4 Z M4.4 12 H19.6",
    // A framed picture with a horizon and a sun.
    "image": "M3.8 5.6 H20.2 V18.4 H3.8 Z M3.8 15.6 L9 10.6 L12.8 14 M12.8 14 L15.7 11.4 L20.2 15.4 M16.9 8.7 A1.3 1.3 0 1 1 14.3 8.7 A1.3 1.3 0 1 1 16.9 8.7 Z",
    // Two boxes converging into one below them: the Merge node's two inputs meeting on
    // a single output.
    "merge": "M3.4 3.9 H9.6 V8.5 H3.4 Z M14.4 3.9 H20.6 V8.5 H14.4 Z M6.5 8.5 V10.6 C6.5 12.4 12 12.4 12 14.2 M17.5 8.5 V10.6 C17.5 12.4 12 12.4 12 14.2 M8.9 15.4 H15.1 V20 H8.9 Z",
    // A box with a corner handle and a rotation arc above it.
    "transform": "M4.4 9.6 H14.4 V19.6 H4.4 Z M14.4 19.6 H19.6 V14.4 M17.2 17.2 L19.6 19.6 M9 6.6 A6 6 0 0 1 19.6 8.4 M19.6 4.9 V8.6 H16",
    // A disc breaking up into shorter and shorter strokes to its right.
    "blur": "M14.2 12 A5.2 5.2 0 1 1 3.8 12 A5.2 5.2 0 1 1 14.2 12 Z M17.2 8.7 V15.3 M20.2 10.4 V13.6",
    // A sheet with a round hole, and a line of the picture that is seen through it.
    "mask": "M4.4 4.4 H19.6 V19.6 H4.4 Z M16.6 12 A4.6 4.6 0 1 1 7.4 12 A4.6 4.6 0 1 1 16.6 12 Z M8.6 14.6 L15.2 9"
}
