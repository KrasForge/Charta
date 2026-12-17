cmake_minimum_required(VERSION 3.16)
project(Charta VERSION 1.0.1 LANGUAGES C CXX)

if(NOT DEFINED IKORE_RELEASE_VERSION)
    set(IKORE_RELEASE_VERSION "1.0.1-dev")
endif()

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/ikore/Version.h
    @ONLY
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Zero-dependency headless C++17 core library (shared by tests, tools, Android JNI, etc.).
add_library(charta_core STATIC
    src/core/EventSystem.cpp
    src/audio/AudioDecodeCompressed.cpp
)
target_compile_features(charta_core PUBLIC cxx_std_17)
target_include_directories(charta_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
if(WIN32)
    target_compile_definitions(charta_core PUBLIC _USE_MATH_DEFINES NOMINMAX)
endif()
if(MSVC)
    target_compile_options(charta_core PUBLIC /utf-8)
endif()

# Headless performance and soak tools.
add_executable(perf_gate tools/perf_gate.cpp)
target_link_libraries(perf_gate PRIVATE charta_core)

add_executable(soak_extended tools/soak_extended.cpp)
target_link_libraries(soak_extended PRIVATE charta_core)

# Headless unit-test suite (registered with CTest under the `headless` label).
option(CHARTA_BUILD_TESTS "Build the headless unit test suite" ON)
if(CHARTA_BUILD_TESTS)
    enable_testing()

    file(GLOB CHARTA_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.cpp")
    list(SORT CHARTA_TEST_SOURCES)

    set(_headless_targets "")
    foreach(_src ${CHARTA_TEST_SOURCES})
        get_filename_component(_name "${_src}" NAME_WE)
        add_executable(${_name} "${_src}")
        target_link_libraries(${_name} PRIVATE charta_core)
        add_test(NAME ${_name} COMMAND ${_name})
        set_tests_properties(${_name} PROPERTIES LABELS headless)
        list(APPEND _headless_targets ${_name})
    endforeach()

    add_custom_target(headless_tests DEPENDS ${_headless_targets})
endif()
