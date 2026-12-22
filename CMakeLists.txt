cmake_minimum_required(VERSION 3.16)
project(Charta VERSION 1.0.1 LANGUAGES C CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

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

# Zero-dependency headless C++17 core library (shared by tests, tools, Android JNI, WASM, etc.).
add_library(charta_core STATIC
    src/core/EventSystem.cpp
    src/audio/AudioDecodeCompressed.cpp
)
add_library(Charta::core ALIAS charta_core)
set_target_properties(charta_core PROPERTIES EXPORT_NAME core)

target_compile_features(charta_core PUBLIC cxx_std_17)
target_include_directories(charta_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/charta>
)
if(WIN32)
    target_compile_definitions(charta_core PUBLIC _USE_MATH_DEFINES NOMINMAX)
endif()
if(MSVC)
    target_compile_options(charta_core PUBLIC /utf-8)
endif()

# Bit-identical results need every multiply and add rounded on its own (CHORA-INV-02). charta_core is
# mostly headers, so the flags have to reach the targets that include them.
foreach(_flags "${CMAKE_CXX_FLAGS}" "${CMAKE_CXX_FLAGS_RELEASE}" "${CMAKE_CXX_FLAGS_DEBUG}"
        "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}" "${CMAKE_CXX_FLAGS_MINSIZEREL}")
    if(_flags MATCHES "(-ffast-math|-Ofast|-funsafe-math-optimizations|-ffp-contract=(fast|on)|[/-]fp:fast)")
        message(FATAL_ERROR "Charta must not be built with fast-math or FP contraction: ${CMAKE_MATCH_1}")
    endif()
endforeach()
if(MSVC)
    target_compile_options(charta_core PUBLIC /fp:precise)
else()
    target_compile_options(charta_core PUBLIC -ffp-contract=off -fno-fast-math)
endif()

option(CHARTA_BUILD_TOOLS "Build headless perf and soak tools" ON)
if(CHARTA_BUILD_TOOLS)
    add_executable(perf_gate tools/perf_gate.cpp)
    target_link_libraries(perf_gate PRIVATE Charta::core)

    add_executable(soak_extended tools/soak_extended.cpp)
    target_link_libraries(soak_extended PRIVATE Charta::core)
endif()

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
        target_link_libraries(${_name} PRIVATE Charta::core)
        target_include_directories(${_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        add_test(NAME ${_name} COMMAND ${_name})
        set_tests_properties(${_name} PROPERTIES LABELS headless)
        list(APPEND _headless_targets ${_name})
    endforeach()

    add_custom_target(headless_tests DEPENDS ${_headless_targets})
endif()

# Chora: headless spatial verification engine built on Charta::core.
option(CHORA_BUILD_ENGINE "Build the Chora verification engine" ON)
if(CHORA_BUILD_ENGINE)
    add_subdirectory(engine)
endif()

# Install & CMake package config export (`find_package(Charta REQUIRED)` / pkg-config).
option(CHARTA_INSTALL "Generate install targets for Charta::core" ON)
if(CHARTA_INSTALL)
    install(TARGETS charta_core
        EXPORT ChartaTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )

    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/src/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/charta
        FILES_MATCHING PATTERN "*.h"
        PATTERN "vendor" EXCLUDE
    )
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/ikore/Version.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/charta/ikore
    )

    install(EXPORT ChartaTargets
        FILE ChartaTargets.cmake
        NAMESPACE Charta::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Charta
    )

    configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ChartaConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/ChartaConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Charta
    )
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/ChartaConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/ChartaConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/ChartaConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Charta
    )

    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/charta_core.pc.in
        ${CMAKE_CURRENT_BINARY_DIR}/charta_core.pc
        @ONLY
    )
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/charta_core.pc
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig
    )
endif()
