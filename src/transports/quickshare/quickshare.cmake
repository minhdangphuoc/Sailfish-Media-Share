# Quick Share transport. Included (not add_subdirectory) from src/CMakeLists.txt so it can extend the
# mediashare target under CMake 3.10 policies.
# OpenSSL: CMake's own finder first, pkg-config as the fallback. On Sailfish the spec uses openssl1.1-devel (same libcrypto as QtNetwork).
# The code uses only calls present in both OpenSSL 1.1.1 and 3.x.
find_package(OpenSSL QUIET)
if(OpenSSL_FOUND)
    set(QUICKSHARE_SSL_TARGET OpenSSL::Crypto)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(QS_OPENSSL REQUIRED IMPORTED_TARGET openssl)
    set(QUICKSHARE_SSL_TARGET PkgConfig::QS_OPENSSL)
endif()
find_package(Qt5 COMPONENTS Concurrent REQUIRED)
find_package(Qt5 COMPONENTS DBus)

set(QUICKSHARE_DIR ${CMAKE_CURRENT_LIST_DIR})
target_sources(mediashare PRIVATE
    ${QUICKSHARE_DIR}/medium.h   # Q_OBJECT header without a .cpp of its own: listed so moc runs
    ${QUICKSHARE_DIR}/upgrade.h  # Q_OBJECT header without a .cpp of its own: listed so moc runs
    ${QUICKSHARE_DIR}/messages.cpp
    ${QUICKSHARE_DIR}/ukey2.cpp
    ${QUICKSHARE_DIR}/mdns.cpp
    ${QUICKSHARE_DIR}/lanmedium.cpp
    ${QUICKSHARE_DIR}/blez.cpp
    ${QUICKSHARE_DIR}/fdlink.cpp
    ${QUICKSHARE_DIR}/bleadvert.cpp
    ${QUICKSHARE_DIR}/bluezrfcomm.cpp
    ${QUICKSHARE_DIR}/btconnectable.cpp
    ${QUICKSHARE_DIR}/connmanjoiner.cpp
    ${QUICKSHARE_DIR}/wifigroupprovider.cpp
    ${QUICKSHARE_DIR}/connection.cpp
    ${QUICKSHARE_DIR}/quicksharetransport.cpp
)
target_include_directories(mediashare PUBLIC ${QUICKSHARE_DIR})
target_link_libraries(mediashare PUBLIC ${QUICKSHARE_SSL_TARGET} Qt5::Concurrent)
if(Qt5DBus_FOUND)
    target_compile_definitions(mediashare PRIVATE QUICKSHARE_HAVE_DBUS)
    target_link_libraries(mediashare PUBLIC Qt5::DBus)
else()
    message(STATUS "Qt5DBus not found: Quick Share BLE uses the no-op backends")
endif()
