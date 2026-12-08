find_package(Qt5 REQUIRED COMPONENTS DBus Sql Network)
find_package(PkgConfig QUIET)

# Quick Share transport: AUTO builds it when its header is in the tree.
set(MEDIASHARE_QUICKSHARE AUTO CACHE STRING "Link the Quick Share transport into the daemon (AUTO, ON, OFF)")
set_property(CACHE MEDIASHARE_QUICKSHARE PROPERTY STRINGS AUTO ON OFF)
set(_qs_dir ${CMAKE_CURRENT_SOURCE_DIR}/../transports/quickshare)
if(MEDIASHARE_QUICKSHARE STREQUAL "ON" OR
   (MEDIASHARE_QUICKSHARE STREQUAL "AUTO" AND EXISTS ${_qs_dir}/quicksharetransport.h))
    set(WITH_QUICKSHARE TRUE)
endif()

# Nemo notifications give Accept/Decline actions on Sailfish; elsewhere fall back to
# org.freedesktop.Notifications.
option(MEDIASHARE_NEMO_NOTIFICATIONS "Use libnemonotifications when found" ON)
if(MEDIASHARE_NEMO_NOTIFICATIONS AND PkgConfig_FOUND)
    pkg_check_modules(NEMONOTIF QUIET nemonotifications-qt5)
endif()

add_library(mediashare-daemon STATIC
    settings.cpp
    history.cpp
    notifier.cpp
    notificationpolicy.cpp
    transferprogress.cpp
    service.cpp
    adaptor.cpp
    receiveserverfactory.cpp
    # AirDrop add-on client: the system-D-Bus backend lives here (needs Qt5::DBus);
    # the abstract backend and the transport itself are in the core lib.
    ../transports/airdrop/airdropdbusbackend.cpp
)
target_include_directories(mediashare-daemon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mediashare-daemon PUBLIC mediashare Qt5::DBus Qt5::Sql Qt5::Network)
if(NEMONOTIF_FOUND)
    target_compile_definitions(mediashare-daemon PUBLIC MEDIASHARE_NEMO_NOTIFICATIONS)
    target_include_directories(mediashare-daemon PUBLIC ${NEMONOTIF_INCLUDE_DIRS})
    target_link_libraries(mediashare-daemon PUBLIC ${NEMONOTIF_LDFLAGS})
endif()

add_executable(media-shared main.cpp)
target_link_libraries(media-shared PRIVATE mediashare-daemon)
if(WITH_QUICKSHARE)
    target_compile_definitions(mediashare-daemon PUBLIC MEDIASHARE_WITH_QUICKSHARE)
    target_include_directories(mediashare-daemon PUBLIC ${_qs_dir})
    message(STATUS "media-shared: Quick Share transport enabled")
endif()

add_executable(mediashare-ctl ctl.cpp)
target_link_libraries(mediashare-ctl PRIVATE Qt5::Core Qt5::DBus)

install(TARGETS media-shared mediashare-ctl RUNTIME DESTINATION bin)
