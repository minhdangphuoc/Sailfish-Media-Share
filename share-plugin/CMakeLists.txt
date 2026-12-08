# System Share sheet entry for Media Share: a transfer-engine sharing plugin (C++) plus its QML
# UI. The .so announces the method, loads the translation catalogue and provides the D-Bus link
# type that the QML (ui/share/MediaShareShare.qml) uses to hand the shared files to the daemon.
pkg_check_modules(NEMOTRANSFERENGINE REQUIRED nemotransferengine-qt5)
find_package(Qt5 REQUIRED COMPONENTS Qml DBus)

add_library(mediashareshareplugin MODULE
    mediasharelink.cpp
    mediasharelink.h
    mediasharepluginfo.cpp
    mediasharepluginfo.h
    mediashareshareplugin.cpp
    mediashareshareplugin.h
)
target_include_directories(mediashareshareplugin PRIVATE ${NEMOTRANSFERENGINE_INCLUDE_DIRS})
target_link_libraries(mediashareshareplugin PRIVATE Qt5::Core Qt5::Qml Qt5::DBus ${NEMOTRANSFERENGINE_LDFLAGS})

# The transfer engine loads sharing plugins from <libdir>/nemo-transferengine/plugins/sharing.
set(SHARE_PLUGIN_LIBDIR lib64 CACHE STRING "Library directory below the install prefix")
install(TARGETS mediashareshareplugin
        LIBRARY DESTINATION ${SHARE_PLUGIN_LIBDIR}/nemo-transferengine/plugins/sharing)
install(FILES ../ui/share/MediaShareShare.qml
        DESTINATION share/nemo-transferengine/plugins/sharing)
