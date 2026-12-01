cmake_minimum_required(VERSION 3.10)
project(mediashare LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(MEDIASHARE_DEV_LOGS "Enable verbose developer logging" ON)
if(MEDIASHARE_DEV_LOGS)
    add_definitions(-DMEDIASHARE_DEV_LOGS)
endif()

find_package(Qt5 REQUIRED COMPONENTS Core Network)
find_package(Qt5 COMPONENTS Test)

add_subdirectory(src)
add_subdirectory(addons/bluetooth)

# The Silica UI only builds where the Sailfish SDK is present (sailfishapp).
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SAILFISHAPP QUIET sailfishapp)
endif()
if(SAILFISHAPP_FOUND)
    add_subdirectory(ui)
endif()

# The system Share sheet plugin needs the transfer engine development files.
if(PkgConfig_FOUND)
    pkg_check_modules(NEMOTRANSFERENGINE QUIET nemotransferengine-qt5)
endif()
if(NEMOTRANSFERENGINE_FOUND)
    add_subdirectory(share-plugin)
endif()

if(Qt5Test_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(tests)
endif()
