cmake_minimum_required(VERSION 3.24)

project(DynamicIsland
    VERSION 0.3.0
    DESCRIPTION "A phone-style dynamic island for the Windows desktop"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "DynamicIsland builds for Windows only.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The portable build carries the C++ runtime inside the executable, so the ZIP
# runs on a machine with nothing installed: no redistributable, no installer.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(DYNAMIC_ISLAND_BUILD_TESTS "Build the DynamicIsland unit tests" ON)
option(DYNAMIC_ISLAND_BUILD_PREVIEW "Build the off-screen preview renderer" ON)

# Every binary lands in build/bin/<config>/ so the documented path stays stable.
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/bin/${config}")
endforeach()

include(cmake/CompilerWarnings.cmake)

# Everything that is not the Win32 entry point lives in a static library so the
# tests and the preview tool link exactly the code the application runs.
add_library(dynamic_island_core STATIC
    src/app/App.cpp
    src/app/AppSettings.cpp
    src/app/AppDaily.cpp
    src/app/Log.cpp
    src/app/SingleInstance.cpp
    src/config/Settings.cpp
    src/media/AppNames.cpp
    src/media/ArtworkCache.cpp
    src/media/FakeMediaSource.cpp
    src/media/MediaController.cpp
    src/media/MediaSource.cpp
    src/media/MediaTypes.cpp
    src/media/SessionStore.cpp
    src/platform/Audio.cpp
    src/platform/Autostart.cpp
    src/platform/Dpi.cpp
    src/platform/FileDialog.cpp
    src/platform/MediaSessionsWinRt.cpp
    src/platform/Monitors.cpp
    src/platform/SystemTheme.cpp
    src/platform/Tray.cpp
    src/platform/Thumbnail.cpp
    src/notify/Reminders.cpp
    src/notify/SoundFiles.cpp
    src/notify/Toast.cpp
    src/prayer/Adhkar.cpp
    src/prayer/PrayerSchedule.cpp
    src/prayer/Planner.cpp
    src/prayer/Places.cpp
    src/prayer/PrayerTimes.cpp
    src/prayer/Solar.cpp
    src/ui/Animation.cpp
    src/ui/IconArt.cpp
    src/ui/Layout.cpp
    src/ui/MapView.cpp
    src/ui/MediaView.cpp
    src/ui/PanelLayout.cpp
    src/ui/SettingsModel.cpp
    src/ui/SettingsView.cpp
    src/ui/PrayerView.cpp
    src/ui/DailyView.cpp
    src/ui/DailyRenderer.cpp
    src/ui/Renderer.cpp
    src/ui/Raster.cpp
    src/ui/Surface.cpp
    src/ui/TextPainter.cpp
    src/ui/Theme.cpp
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
        # The adhan sound picker asks the shell for its file dialog.
        uuid
        gdi32
        advapi32
        shcore
        windowscodecs
        # The Windows Runtime projection the media sessions are read through.
        WindowsApp
        # The adhan: Media Foundation decodes the file, XAudio2 plays it.
        mfplat
        mfreadwrite
        mfuuid
        xaudio2
)

dynamic_island_set_warnings(dynamic_island_core)

enable_language(RC)
configure_file(src/app/Version.rc.in Version.rc @ONLY)
add_executable(DynamicIsland WIN32
    src/app/main.cpp
    src/app/DynamicIsland.manifest
    "${CMAKE_CURRENT_BINARY_DIR}/Version.rc"
)
target_link_libraries(DynamicIsland PRIVATE dynamic_island_core)
if(MSVC)
    # Only the playback worker needs the Media Foundation decoder stack.
    target_link_libraries(DynamicIsland PRIVATE delayimp)
    target_link_options(DynamicIsland PRIVATE /DELAYLOAD:MFPlat.DLL /DELAYLOAD:MFReadWrite.dll)
endif()
dynamic_island_set_warnings(DynamicIsland)

# Keep optional recordings outside sounds/, which is scanned for automatic playback.
add_custom_target(adhan_demos
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/adhan"
            "${CMAKE_BINARY_DIR}/bin/$<CONFIG>/demos"
    VERBATIM
)
add_dependencies(DynamicIsland adhan_demos)

if(DYNAMIC_ISLAND_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(DYNAMIC_ISLAND_BUILD_PREVIEW)
    # Draws the island's real renderer into off-screen bitmaps and writes PNGs.
    # CI runs it after the tests so every push carries a picture of the build.
    add_executable(DynamicIslandPreview tools/preview/main.cpp)
    target_link_libraries(DynamicIslandPreview PRIVATE dynamic_island_core)
    dynamic_island_set_warnings(DynamicIslandPreview)
endif()
