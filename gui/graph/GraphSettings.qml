pragma Singleton

import QtCore

// How somebody likes their graph: kept on this computer, for every project. What the nodes
// look like is kept for each project apart, because which look works depends on how large the
// project is.
//
// Not in the project file. That is a template to give away, and none of this changes a
// picture (ADR-0017). The view itself -- where it is and how far in -- is kept nowhere: a
// project opens with all of it in sight.
Settings {
    id: settings

    category: "graph"

    /// Nodes land on the grid when they are let go.
    property bool snap: true
    /// Pipes go down, across and down instead of in a curve.
    property bool squaredPipes: false
    /// Show the map while some node is out of sight.
    property bool overviewMap: true

    /// What a project that nobody has chosen a look for is shown in: a key of
    /// GraphLayout.looks.
    readonly property string firstLook: "small"
    /// { project file: look }, as JSON, the one chosen last at the end.
    property string looks: "{}"

    function lookOf(file) {
        const look = settings.allLooks()[file]
        return GraphLayout.looks[look] ? look : settings.firstLook
    }

    function rememberLook(file, look) {
        if (file === "")
            return
        const all = settings.allLooks()
        delete all[file] // or it would keep its old place in the order
        all[file] = look
        // Enough for anybody, and it does not grow for ever.
        for (const oldest of Object.keys(all).slice(0, -200))
            delete all[oldest]
        settings.looks = JSON.stringify(all)
    }

    /// The settings file is the user's to edit, and to get wrong.
    function allLooks() {
        try {
            return JSON.parse(settings.looks) ?? {}
        } catch (error) {
            return {}
        }
    }
}
