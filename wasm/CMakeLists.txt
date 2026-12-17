cmake_minimum_required(VERSION 3.16)
project(charta_wasm VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(CHARTA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

if(EMSCRIPTEN)
    add_executable(charta_wasm
        charta_wasm.cpp
    )
    target_compile_features(charta_wasm PRIVATE cxx_std_17)
    target_include_directories(charta_wasm PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CHARTA_ROOT}/src"
    )
    target_compile_options(charta_wasm PRIVATE
        -O2
        -Wall
        -Wextra
    )
    set_target_properties(charta_wasm PROPERTIES
        OUTPUT_NAME "charta_wasm"
        SUFFIX ".mjs"
    )
    target_link_options(charta_wasm PRIVATE
        -O2
        --bind
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sEXPORT_NAME=createChartaModule
        -sALLOW_MEMORY_GROWTH=1
        -sENVIRONMENT=web,webview,worker,node
    )
else()
    enable_testing()

    add_executable(test_wasm_bridge
        test_wasm_bridge.cpp
        charta_wasm.cpp
    )
    target_compile_features(test_wasm_bridge PRIVATE cxx_std_17)
    target_include_directories(test_wasm_bridge PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CHARTA_ROOT}/src"
    )
    if(MSVC)
        target_compile_options(test_wasm_bridge PRIVATE /W4 /utf-8)
        target_compile_definitions(test_wasm_bridge PRIVATE _USE_MATH_DEFINES NOMINMAX)
    else()
        target_compile_options(test_wasm_bridge PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME test_wasm_bridge COMMAND test_wasm_bridge)
endif()
