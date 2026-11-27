# pandaX unit tests (macros, schedules, settings storage).
#   cmake --build build/win-x64 --config Release --target pandax_tests
#   ctest --test-dir build/win-x64 -C Release --output-on-failure
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Test)

set(CMAKE_AUTOMOC ON)
set(APP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../QtScrcpy)

add_executable(pandax_tests
    tst_pandax.cpp
    ${APP_DIR}/macro/macro.cpp
    ${APP_DIR}/macro/macroplayer.cpp
    ${APP_DIR}/macro/schedule.cpp
    ${APP_DIR}/util/pandasettings.cpp
)
target_include_directories(pandax_tests PRIVATE ${APP_DIR}/macro ${APP_DIR}/util)
target_link_libraries(pandax_tests PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)
if (MSVC)
    target_compile_options(pandax_tests PRIVATE /utf-8 /W3 /WX)
    # Qt 5.15's qtest.h uses stdext::checked_array_iterator, deprecated in newer MSVC STL.
    target_compile_definitions(pandax_tests PRIVATE _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING)
endif()

add_test(NAME pandax_tests COMMAND pandax_tests)
# Qt DLLs are not next to the test exe; put Qt's bin folder on PATH for ctest.
get_target_property(_qmake Qt${QT_VERSION_MAJOR}::qmake IMPORTED_LOCATION)
get_filename_component(_qt_bin ${_qmake} DIRECTORY)
set_tests_properties(pandax_tests PROPERTIES ENVIRONMENT "PATH=${_qt_bin};$ENV{PATH}")
