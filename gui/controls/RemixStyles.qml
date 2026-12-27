import QtQuick

// The usual remixes, one click each. Each is one remix as well as one undo.
StyleButtons {
    // The track as it was imported.
    start: ({
        speed: 1, keepPitch: false, pitch: 0,
        eqBass: 0, eqLowMids: 0, eqMids: 0, eqHighMids: 0, eqTreble: 0
    })
    styles: [
        { key: "original", text: qsTr("Original"), changes: {} },
        { key: "nightcore", text: qsTr("Nightcore"), changes: { speed: 1.25 } },
        { key: "slowed", text: qsTr("Slowed"), changes: { speed: 0.85 } },
        { key: "slowedBass", text: qsTr("Slowed + bass"), changes: { speed: 0.85, eqBass: 8 } },
        { key: "bass", text: qsTr("Bass boosted"), changes: { eqBass: 8 } }
    ]
}
