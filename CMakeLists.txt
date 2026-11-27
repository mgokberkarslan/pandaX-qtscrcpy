cmake_minimum_required(VERSION 3.19 FATAL_ERROR)
project(all)

add_subdirectory(QtScrcpy)

# pandaX unit tests
option(PANDAX_BUILD_TESTS "Build pandaX unit tests" ON)
if (PANDAX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
