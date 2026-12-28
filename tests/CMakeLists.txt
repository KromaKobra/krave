qt_add_executable(tst_fft tst_fft.cpp)
target_link_libraries(tst_fft PRIVATE krave_core Qt6::Test)
set_target_properties(tst_fft PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_fft COMMAND tst_fft)

# What a remix sounds like. Qt Core only, too.
qt_add_executable(tst_remix tst_remix.cpp)
target_link_libraries(tst_remix PRIVATE krave_core Qt6::Test)
set_target_properties(tst_remix PROPERTIES WIN32_EXECUTABLE FALSE)
# It makes and measures minutes of sound, which takes three times as long unoptimized.
if(NOT MSVC)
    set_source_files_properties(tst_remix.cpp PROPERTIES COMPILE_OPTIONS -O2)
endif()
add_test(NAME tst_remix COMMAND tst_remix)

# Which H.264 encoder an export asks for. Qt Core only, like tst_fft.
qt_add_executable(tst_h264 tst_h264.cpp)
target_link_libraries(tst_h264 PRIVATE krave_core Qt6::Test)
set_target_properties(tst_h264 PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_h264 COMMAND tst_h264)

# Project round-trip needs the Layer/Project classes. They come from krave_document, which
# carries its own include directory and Qt dependencies -- so splitting the model
# into more files cannot break this target.
qt_add_executable(tst_project tst_project.cpp)
target_link_libraries(tst_project PRIVATE krave_document Qt6::Test)
# The smoke test loads every file in examples/.
target_compile_definitions(tst_project PRIVATE
    MV_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
set_target_properties(tst_project PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_project COMMAND tst_project)

# Graph topology: the port table, link validation, the flatten. Separate from
# tst_project so a broken flatten and a broken round-trip report separately.
qt_add_executable(tst_graph tst_graph.cpp)
target_link_libraries(tst_graph PRIVATE krave_document Qt6::Test)
set_target_properties(tst_graph PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_graph COMMAND tst_graph)

# Undo. Headless like the two above; that a drag in the editor is one step is tst_ui's.
qt_add_executable(tst_history tst_history.cpp)
target_link_libraries(tst_history PRIVATE krave_document Qt6::Test)
set_target_properties(tst_history PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_history COMMAND tst_history)

# Copying and pasting nodes. Not in tst_history, because a clipboard takes a platform.
qt_add_executable(tst_clipboard tst_clipboard.cpp)
target_link_libraries(tst_clipboard PRIVATE krave_document Qt6::Test)
set_target_properties(tst_clipboard PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_clipboard COMMAND tst_clipboard)

# Lyrics: reading a file, and which line is where at which moment.
qt_add_executable(tst_lyrics tst_lyrics.cpp)
target_link_libraries(tst_lyrics PRIVATE krave_document Qt6::Test)
set_target_properties(tst_lyrics PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_lyrics COMMAND tst_lyrics)

# What the editor reopens on launch. Qt Core only, so unlike the two above this
# one needs no platform plugin.
qt_add_executable(tst_session tst_session.cpp)
target_link_libraries(tst_session PRIVATE krave_document Qt6::Test)
set_target_properties(tst_session PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_session COMMAND tst_session)

# A remix taking over from the track mid-song. Two of its cases want something to play on, and
# skip without.
qt_add_executable(tst_playback tst_playback.cpp)
target_link_libraries(tst_playback PRIVATE krave_engine Qt6::Test)
set_target_properties(tst_playback PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_playback COMMAND tst_playback)

# The pictures on the cards, from the copied elements on. How they are copied is tst_ui's.
qt_add_executable(tst_pictures tst_pictures.cpp)
target_link_libraries(tst_pictures PRIVATE krave_engine Qt6::Test)
set_target_properties(tst_pictures PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_pictures COMMAND tst_pictures)

# The picture without the editor. krave_gui and Quilt are left out of this line on
# purpose: that is the test. See tst_canvas.cpp.
qt_add_executable(tst_canvas tst_canvas.cpp)
target_link_libraries(tst_canvas PRIVATE
    krave_document krave_canvas krave_canvasplugin Qt6::Test)
# One test reads the QML itself: that every linkable setting is drawn from its live value.
target_compile_definitions(tst_canvas PRIVATE
    MV_CANVAS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../gui/canvas")
set_target_properties(tst_canvas PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_canvas COMMAND tst_canvas)

# The editor itself: loads the real Main.qml and fails on any QML warning. The only
# test that sees the editor's QML -- everything above stops at the canvas.
qt_add_executable(tst_ui tst_ui.cpp)
target_link_libraries(tst_ui PRIVATE krave_gui krave_guiplugin Qt6::Test)
target_compile_definitions(tst_ui PRIVATE
    MV_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
set_target_properties(tst_ui PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME tst_ui COMMAND tst_ui)

# These build a QGuiApplication only to own the QML engine types -- they open no
# window. Forcing the offscreen platform keeps them runnable over SSH, in CI and
# in the Nix build sandbox, where connecting to a display server would abort.
set_tests_properties(tst_project tst_graph tst_clipboard tst_playback tst_pictures tst_canvas tst_ui PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
