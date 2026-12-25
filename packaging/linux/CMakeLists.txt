# What makes Krave an application to a Linux desktop rather than a bare window: an entry
# in the launcher, and the icon it is drawn with.
install(FILES krave.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

foreach(size IN ITEMS 64 512)
    install(FILES ${PROJECT_SOURCE_DIR}/assets/logo-${size}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
        RENAME krave.png)
endforeach()

if(NOT KRAVE_BUNDLE)
    return()
endif()

# From here on, for release.sh: Qt, its plugins and its QML, installed beside Krave.

# Every library Krave needs goes in, apart from the ones named here, which have to be the
# system's own. They belong to its graphics driver, its C library or a service it runs, or
# the driver uses them too, and an older copy from here would break it. It is AppImage's
# list (https://github.com/AppImageCommunity/pkg2appimage/blob/master/excludelist) as far as
# it concerns Krave, and D-Bus, systemd and zstd, which every desktop has.
set(from_the_system
    ld-linux-x86-64 libc libm libdl librt libpthread libresolv libstdc\\+\\+ libgcc_s
    libGL libEGL libGLX libGLdispatch libOpenGL libdrm libgbm libvulkan
    libX11 libX11-xcb libxcb libxcb-dri2 libxcb-dri3 libwayland-client
    libasound libpipewire-0.3 libdbus-1 libsystemd
    libfontconfig libfreetype libharfbuzz libexpat libz libzstd libuuid
)
list(JOIN from_the_system "|" from_the_system)

# Both are about the regular expression below reaching Qt's script in one piece.
qt_policy(SET QTP0007 NEW)
qt_policy(SET QTP0008 NEW)
qt_generate_deploy_qml_app_script(
    TARGET krave
    OUTPUT_SCRIPT deploy_script
    NO_TRANSLATIONS
    # libstdc++ is the system's; see above.
    NO_COMPILER_RUNTIME
    # Qt adds only X11 by itself. Offscreen is for testing.
    INCLUDE_PLUGINS qwayland qoffscreen
    # A theme plugin that is GTK, all of it. main.cpp gets the desktop's file dialogs
    # another way. The others are for a screen with no desktop on it.
    EXCLUDE_PLUGINS qgtk3 qeglfs qlinuxfb qminimal qminimalegl qvkkhrdisplay qvnc
    # Krave plays sound through QAudioSink, which needs no multimedia plugin; that one is a
    # second ffmpeg. Nor does it use the network.
    EXCLUDE_PLUGIN_TYPES
        multimedia networkinformation tls qmltooling egldeviceintegrations generic
    POST_EXCLUDE_REGEXES "/(${from_the_system})\\.so"
)
install(SCRIPT ${deploy_script})
