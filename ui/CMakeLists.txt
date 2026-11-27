find_package(PkgConfig REQUIRED)
pkg_check_modules(SAILFISHAPP REQUIRED sailfishapp)
find_package(Qt5 REQUIRED COMPONENTS Gui Qml Quick DBus)
find_package(Qt5LinguistTools QUIET)

add_executable(media-share
    src/main.cpp
    src/mediashareclient.cpp
    src/maplistmodel.cpp
    src/transferbook.cpp
    src/uiservice.cpp
)
target_include_directories(media-share PRIVATE ${SAILFISHAPP_INCLUDE_DIRS})
target_link_libraries(media-share PRIVATE Qt5::Gui Qt5::Qml Qt5::Quick Qt5::DBus ${SAILFISHAPP_LDFLAGS})
# SailfishApp loads the app as a position independent executable through invoker
set_target_properties(media-share PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    LINK_FLAGS "-pie -rdynamic")

install(TARGETS media-share RUNTIME DESTINATION bin)
install(DIRECTORY qml DESTINATION share/media-share)
install(FILES data/media-share.desktop DESTINATION share/applications)
foreach(size 86 108 128 172)
    install(FILES data/icons/${size}x${size}/media-share.png
            DESTINATION share/icons/hicolor/${size}x${size}/apps)
endforeach()
install(FILES data/icons/media-share.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES data/org.mediashare.ui.service DESTINATION share/dbus-1/services)
install(FILES data/MediaShare.permission DESTINATION /etc/sailjail/permissions)
# The share sheet QML (share/MediaShareShare.qml) is installed by ../share-plugin together
# with the transfer-engine plugin that announces it.

# The QML uses qsTrId("id") with //% English text. The .ts is id based and carries the English
# text as the translation, so it must be compiled with lrelease -idbased (qt5_add_translation
# does not pass it and would produce an empty .qm). media-share.qm is the plain fallback that the
# app loads when no locale specific file exists; media-share-en.qm serves English locales.
if(Qt5LinguistTools_FOUND)
    set(QM_FILE ${CMAKE_CURRENT_BINARY_DIR}/media-share.qm)
    set(QM_FILE_EN ${CMAKE_CURRENT_BINARY_DIR}/media-share-en.qm)
    set(TS_FILE ${CMAKE_CURRENT_SOURCE_DIR}/translations/media-share.ts)
    add_custom_command(OUTPUT ${QM_FILE} ${QM_FILE_EN}
        COMMAND ${Qt5_LRELEASE_EXECUTABLE} -idbased ${TS_FILE} -qm ${QM_FILE}
        COMMAND ${CMAKE_COMMAND} -E copy ${QM_FILE} ${QM_FILE_EN}
        DEPENDS ${TS_FILE}
        COMMENT "Compiling translations")
    add_custom_target(media-share-translations ALL DEPENDS ${QM_FILE} ${QM_FILE_EN})
    install(FILES ${QM_FILE} ${QM_FILE_EN} DESTINATION share/media-share/translations)
    # The home screen resolves X-MeeGo-Translation-Catalog from /usr/share/translations
    # (UNVERIFIED for third party apps).
    install(FILES ${QM_FILE} ${QM_FILE_EN} DESTINATION share/translations)
else()
    message(FATAL_ERROR "Qt5LinguistTools is required to build the translations")
endif()
