# Each tests/test_*.cpp becomes one QtTest executable linked to libmediashare.
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp)
foreach(src ${TEST_SOURCES})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_link_libraries(${name} PRIVATE mediashare Qt5::Test)
    # The daemon-side tests (service, notification policy) need the daemon library.
    if(TARGET mediashare-daemon)
        target_link_libraries(${name} PRIVATE mediashare-daemon)
    endif()
    add_test(NAME ${name} COMMAND ${name})
endforeach()

# One id must have one English text, and every id used in the sources must be in the catalogue.
find_program(PYTHON3_EXECUTABLE python3)
if(PYTHON3_EXECUTABLE)
    add_test(NAME check_translation_ids
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_translation_ids.py ${CMAKE_SOURCE_DIR})
endif()
