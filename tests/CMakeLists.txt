include(CTest)

# Tests that talk to D-Bus get a private session bus, never the developer's own.
# Without dbus-run-session they skip the parts that need a bus unless
# RO_REQUIRE_DBUS_TESTS is enabled.
option(RO_REQUIRE_DBUS_TESTS
    "Fail CMake configuration if dbus-run-session is unavailable for D-Bus tests"
    OFF)
find_program(DBUS_RUN_SESSION dbus-run-session)
set(RO_PRIVATE_BUS "")
if(DBUS_RUN_SESSION)
    set(RO_PRIVATE_BUS
        ${DBUS_RUN_SESSION}
        --config-file=${CMAKE_CURRENT_SOURCE_DIR}/private-session.conf
        --)
elseif(RO_REQUIRE_DBUS_TESTS)
    message(FATAL_ERROR
        "RO_REQUIRE_DBUS_TESTS is ON, but dbus-run-session was not found. "
        "Install dbus-daemon / dbus-run-session or set -DRO_REQUIRE_DBUS_TESTS=OFF.")
endif()

macro(add_ro_test TEST_NAME TEST_SOURCE)
    add_executable(${TEST_NAME}
        ${TEST_SOURCE}
    )
    target_link_libraries(${TEST_NAME} PRIVATE
        ro-screenshot-core
        Qt6::Test
    )
    add_test(NAME ${TEST_NAME} COMMAND ${ARGN} $<TARGET_FILE:${TEST_NAME}>)
endmacro()

add_ro_test(test_settings test_settings.cpp)
add_ro_test(test_library test_library.cpp)
add_ro_test(test_capture test_capture.cpp)
add_ro_test(test_ui_preferences test_ui_preferences.cpp)
add_ro_test(test_multi_monitor_geometry test_multi_monitor_geometry.cpp)
add_ro_test(test_safe_image_io test_safe_image_io.cpp)
add_ro_test(test_portal_backend test_portal_backend.cpp ${RO_PRIVATE_BUS})
add_ro_test(test_shortcuts_and_advanced test_shortcuts_and_advanced.cpp)
target_compile_definitions(test_shortcuts_and_advanced PRIVATE
    RO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_ro_test(test_cli_dbus test_cli_dbus.cpp ${RO_PRIVATE_BUS})
add_ro_test(test_portal_file test_portal_file.cpp ${RO_PRIVATE_BUS})
add_ro_test(test_innovations test_innovations.cpp)

find_package(Qt6 6.5 REQUIRED COMPONENTS QuickTest QuickControls2)
add_executable(test_theme test_theme.cpp)
target_link_libraries(test_theme PRIVATE Qt6::QuickTest Qt6::QuickControls2 Qt6::Svg)
target_include_directories(test_theme PRIVATE "${PROJECT_SOURCE_DIR}/src")
qt_add_resources(test_theme theme_icons
    PREFIX "/qt/qml/ro_screenshot"
    BASE "${PROJECT_SOURCE_DIR}/src/ui"
    FILES "${PROJECT_SOURCE_DIR}/src/ui/assets/icon-folder.svg")
file(GLOB RO_THEME_COMPONENTS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/ui/qml/components/*.qml")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/theme-fixtures")
set(RO_THEME_QMLDIR "")
foreach(component IN LISTS RO_THEME_COMPONENTS)
    get_filename_component(type "${component}" NAME_WE)
    configure_file("${component}" "theme-fixtures/${type}.qml" COPYONLY)
    if(type MATCHES "^(RoPalette|RoTokens|RoMotionScale)$")
        string(APPEND RO_THEME_QMLDIR "singleton ${type} 1.0 ${type}.qml\n")
    else()
        string(APPEND RO_THEME_QMLDIR "${type} 1.0 ${type}.qml\n")
    endif()
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/theme-fixtures/qmldir" "${RO_THEME_QMLDIR}")
configure_file("${PROJECT_SOURCE_DIR}/src/ui/qml/components/Palettes.js" "theme-fixtures/Palettes.js" COPYONLY)
configure_file(qml/tst_theme.qml qml/tst_theme.qml COPYONLY)
add_test(NAME test_theme COMMAND test_theme -input "${CMAKE_CURRENT_BINARY_DIR}/qml")
set_tests_properties(test_theme PROPERTIES ENVIRONMENT "QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Material")
