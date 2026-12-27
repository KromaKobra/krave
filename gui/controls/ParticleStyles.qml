import QtQuick

// Kinds of particles, one click each.
//
// The colours are left as they are. Which ones suit depends on the picture behind, and somebody who
// has found them wants to see the other styles in the same.
StyleButtons {
    id: root

    // As on a new node.
    start: ({
        shape: "glow", blendMode: "add", count: 160, size: 0.008, sizeVariation: 0.6, stretch: 0,
        brightness: 1, twinkle: 0.5, twinkleSpeed: 0.25,
        motion: "drift", speed: 0.03, direction: 20, spread: 120, sway: 0.03, swaySpeed: 0.1,
        depth: 0.6, defocus: 0.03, focus: 0.4
    })
    styles: [
        { key: "dust", text: qsTr("Dust"), changes: {} },
        { key: "bokeh", text: qsTr("Bokeh"),
          changes: { shape: "disc", count: 60, size: 0.012, brightness: 1.6, twinkle: 0.4,
                     twinkleSpeed: 0.12, speed: 0.015, direction: 0, spread: 180, swaySpeed: 0.05,
                     depth: 0.8, defocus: 0.11, focus: 0 } },
        { key: "snow", text: qsTr("Snow"),
          changes: { count: 320, size: 0.007, sizeVariation: 0.5, twinkle: 0, speed: 0.12,
                     direction: 170, spread: 30, swaySpeed: 0.2, depth: 0.8, focus: 0.45 } },
        { key: "rain", text: qsTr("Rain"),
          changes: { count: 300, size: 0.0025, sizeVariation: 0.3, stretch: 18, twinkle: 0, speed: 1.1,
                     direction: 184, spread: 2, sway: 0, depth: 0.8, defocus: 0.004, focus: 0.5 } },
        { key: "embers", text: qsTr("Embers"),
          changes: { count: 140, size: 0.005, stretch: 1.2, brightness: 2.2, twinkle: 0.6,
                     twinkleSpeed: 0.9, speed: 0.16, direction: 8, spread: 40, sway: 0.05,
                     swaySpeed: 0.35, depth: 0.7, defocus: 0.02, focus: 0.5 } },
        { key: "fireflies", text: qsTr("Fireflies"),
          changes: { count: 45, size: 0.009, brightness: 1.8, twinkle: 1, twinkleSpeed: 0.3,
                     speed: 0.02, direction: 0, spread: 360, sway: 0.09, swaySpeed: 0.12, focus: 0.5 } },
        // Things and not light, so they cover what is behind them.
        { key: "petals", text: qsTr("Petals"),
          changes: { shape: "petal", blendMode: "normal", count: 30, size: 0.045, sizeVariation: 0.4,
                     twinkle: 0, speed: 0.08, direction: 140, spread: 40, sway: 0.06, swaySpeed: 0.12,
                     depth: 0.8, focus: 0.35 } },
        { key: "sparkles", text: qsTr("Sparkles"),
          changes: { shape: "star", count: 70, size: 0.016, brightness: 1.3, twinkle: 0.9,
                     twinkleSpeed: 0.3, speed: 0.01, direction: 0, spread: 360, sway: 0.02,
                     swaySpeed: 0.05, depth: 0.8, defocus: 0 } },
        { key: "warp", text: qsTr("Warp"),
          changes: { motion: "flight", count: 400, size: 0.006, stretch: 5, brightness: 1.3, twinkle: 0,
                     speed: 0.25, sway: 0, defocus: 0.01, focus: 0.7 } }
    ]
}
