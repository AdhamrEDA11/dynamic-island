cmake_minimum_required(VERSION 3.24)

project(DynamicIsland
    VERSION 0.1.0
    DESCRIPTION "A phone-style dynamic island for the Windows desktop"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "DynamicIsland builds for Windows only.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DYNAMIC_ISLAND_BUILD_TESTS "Build the DynamicIsland unit tests" ON)

# Every binary lands in build/bin/<config>/ so the documented path stays stable.
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/bin/${config}")
endforeach()

include(cmake/CompilerWarnings.cmake)

# Everything that is not the Win32 entry point lives in a static library so the
# test executable links exactly the code the application runs.
add_library(dynamic_island_core STATIC
    src/app/App.cpp
    src/app/Log.cpp
    src/app/SingleInstance.cpp
    src/config/Settings.cpp
    src/platform/Dpi.cpp
)

target_include_directories(dynamic_island_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
# Vendored single-header libraries are included as SYSTEM so their warnings stay quiet.
target_include_directories(dynamic_island_core
    SYSTEM PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
)

target_compile_definitions(dynamic_island_core
    PUBLIC
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        WINVER=0x0A00
        _WIN32_WINNT=0x0A00
)

target_link_libraries(dynamic_island_core
    PUBLIC
        user32
        shell32
        ole32
)

dynamic_island_set_warnings(dynamic_island_core)

add_executable(DynamicIsland WIN32
    src/app/main.cpp
)
target_link_libraries(DynamicIsland PRIVATE dynamic_island_core)
dynamic_island_set_warnings(DynamicIsland)

if(DYNAMIC_ISLAND_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
