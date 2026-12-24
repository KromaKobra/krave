# What makes Krave an application to a Linux desktop rather than a bare window: an entry
# in the launcher, and the icon it is drawn with. The Fedora and Arch packages both get
# these from `cmake --install`.
install(FILES krave.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

foreach(size IN ITEMS 64 512)
    install(FILES ${PROJECT_SOURCE_DIR}/assets/logo-${size}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
        RENAME krave.png)
endforeach()
