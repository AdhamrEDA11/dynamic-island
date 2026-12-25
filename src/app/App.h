#pragma once

#include <windows.h>

#include <filesystem>

#include "config/Settings.h"

namespace di {

// Owns the island window and the message loop.
//
// Phase 0 draws an empty, frameless, always-on-top window: the surface later
// phases paint the pill, the panel and their content on. Window creation, the
// message loop and the settings round-trip live here so Phase 1 can replace the
// painting without touching the application lifetime.
class App {
public:
    static constexpr wchar_t kWindowClass[] = L"DynamicIsland.Window";
    static constexpr wchar_t kWindowTitle[] = L"Dynamic Island";

    App(config::Settings settings, std::filesystem::path configPath);
    ~App();

    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // Registers the window class and creates and shows the window.
    bool Create();

    // Runs the message loop until the window closes. Returns the process exit code.
    int Run();

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void Paint(HWND window);

    // Writes the current settings back to disk. Called once, on shutdown.
    void PersistSettings();

    config::Settings settings_;
    std::filesystem::path configPath_;
    HWND window_ = nullptr;
    HBRUSH background_ = nullptr;
    bool settingsPersisted_ = false;
};

}  // namespace di
