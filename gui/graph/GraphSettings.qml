pragma Singleton

import QtCore

// How somebody likes their graph: kept on this computer, for every project.
//
// Not in the project file. That is a template to give away, and none of this changes a
// picture (ADR-0017). The view itself -- where it is and how far in -- is kept nowhere: a
// project opens with all of it in sight.
Settings {
    category: "graph"

    /// Nodes land on the grid when they are let go.
    property bool snap: true
    /// Pipes go down, across and down instead of in a curve.
    property bool squaredPipes: false
    /// Show the map while some node is out of sight.
    property bool overviewMap: true
}
