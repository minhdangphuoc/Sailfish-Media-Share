# mediashare-btd: optional privileged helper, see btd.cpp. Installed by its own package
# (packaging/mediashare-bluetooth.spec), never by the main media-share package.
find_package(Qt5 COMPONENTS DBus)
if(Qt5DBus_FOUND)
    add_executable(mediashare-btd btd.cpp)
    target_link_libraries(mediashare-btd PRIVATE Qt5::Core Qt5::DBus)
    install(TARGETS mediashare-btd RUNTIME DESTINATION bin)
    install(PROGRAMS p2p/udhcpc-script DESTINATION libexec/mediashare-btd)
endif()

# Own P2P-enabled wpa_supplicant for Wi-Fi Direct offers (hostap, BSD license; needs libnl-devel).
# Point MEDIASHARE_HOSTAP_SOURCE at an unpacked wpa_supplicant release; without it the helper
# offers a plain access point.
set(MEDIASHARE_HOSTAP_SOURCE "" CACHE PATH "Unpacked wpa_supplicant (hostap) release")
if(MEDIASHARE_HOSTAP_SOURCE)
    set(HOSTAP_BUILD ${CMAKE_CURRENT_BINARY_DIR}/hostap)
    set(HOSTAP_BIN ${HOSTAP_BUILD}/wpa_supplicant/wpa_supplicant ${HOSTAP_BUILD}/wpa_supplicant/wpa_cli)
    add_custom_command(OUTPUT ${HOSTAP_BIN}
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${MEDIASHARE_HOSTAP_SOURCE} ${HOSTAP_BUILD}
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/p2p/wpa_supplicant.config
                ${HOSTAP_BUILD}/wpa_supplicant/.config
        COMMAND make -C ${HOSTAP_BUILD}/wpa_supplicant CC=${CMAKE_C_COMPILER} wpa_supplicant wpa_cli
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/p2p/wpa_supplicant.config
        COMMENT "Building the P2P wpa_supplicant")
    add_custom_target(p2p-supplicant ALL DEPENDS ${HOSTAP_BIN})
    install(PROGRAMS ${HOSTAP_BIN} DESTINATION libexec/mediashare-btd)
    install(FILES ${MEDIASHARE_HOSTAP_SOURCE}/COPYING DESTINATION share/licenses/mediashare-bluetooth
            RENAME hostap-COPYING)
endif()
