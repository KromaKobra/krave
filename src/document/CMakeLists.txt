# krave_document: what a project is -- node types, the graph, the flatten and load/save.
#
# A library of its own so the tests can link it rather than listing its .cpp files one by
# one. That list drifted every time the model was split into another file, and a test
# target that silently stops compiling half the model is a bad way to find out.
#
# No Quick and no Multimedia here: what needs those is in src/engine, so this library
# builds and tests headless.
add_library(krave_document STATIC
    Drive.h            Drive.cpp
    DriveRunner.h      DriveRunner.cpp
    History.h          History.cpp
    Lyrics.h           Lyrics.cpp
    Node.h             Node.cpp
    NodeClipboard.h    NodeClipboard.cpp
    NodeGraph.h        NodeGraph.cpp
    NodePorts.h        NodePorts.cpp
    Project.h          Project.cpp
    RenderList.h       RenderList.cpp
    Session.h          Session.cpp
    Snapshot.h         Snapshot.cpp
    TextEffects.h      TextEffects.cpp
    Wiggle.h           Wiggle.cpp
)

target_include_directories(krave_document PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(krave_document PUBLIC
    krave_core
    Qt6::Core
    Qt6::Gui   # QColor on the node properties, and the clipboard
    Qt6::Qml   # QQmlEngine::setObjectOwnership, Q_INVOKABLE registration
)

set_target_properties(krave_document PROPERTIES AUTOMOC ON)
