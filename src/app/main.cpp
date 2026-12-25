// DynamicIsland - a phone-style dynamic island for the Windows desktop.
//
// Phase 0: bring up the process, load settings, guard against a second copy,
// show the empty always-on-top window and shut down cleanly.

#include <windows.h>

#include <filesystem>
#include <string>

#include "app/App.h"
#include "app/Log.h"
#include "app/SingleInstance.h"
#include "config/Settings.h"
#include "platform/Dpi.h"

namespace {

// Local\ scopes the mutex to the logged-in session, which is what "one widget
// per user" means here.
constexpr wchar_t kInstanceMutex[] = L"Local\\DynamicIsland.SingleInstance";

const wchar_t* DescribeLoadStatus(di::config::LoadStatus status) {
    switch (status) {
        case di::config::LoadStatus::Loaded:
            return "loaded settings from";
        case di::config::LoadStatus::CreatedDefaults:
            return "no settings file yet; wrote defaults to";
        case di::config::LoadStatus::ParseError:
            return "could not read the settings file; using defaults and leaving it untouched:";
    }
    return "settings:";
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previousInstance, PWSTR commandLine, int showCommand) {
    UNREFERENCED_PARAMETER(instance);
    UNREFERENCED_PARAMETER(previousInstance);
    UNREFERENCED_PARAMETER(commandLine);
    UNREFERENCED_PARAMETER(showCommand);

    const bool dpiAware = di::platform::EnablePerMonitorDpiAwareness();

    const std::filesystem::path logPath = di::config::DefaultLogPath();
    const std::filesystem::path configPath = di::config::DefaultConfigPath();

    // Open the log before anything else so a failure has somewhere to go, then
    // reopen it once the configured level is known.
    const bool logOpened = di::Log::Initialize(logPath, di::LogLevel::Info);

    if (!dpiAware) {
        di::Log::Warning("per-monitor DPI awareness is unavailable; the widget may look scaled");
    }

    const di::config::LoadOutcome outcome = di::config::Load(configPath);
    di::Log::Info(std::string(DescribeLoadStatus(outcome.status)) + " " + configPath.string());

    if (logOpened) {
        di::Log::Initialize(logPath, di::ParseLogLevel(outcome.settings.logging.level));
    }

    di::SingleInstance singleInstance;
    if (!singleInstance.Acquire(kInstanceMutex)) {
        di::Log::Info("another instance is already running; activating it and exiting");
        di::SingleInstance::ActivateExistingWindow(di::App::kWindowClass);
        di::Log::Shutdown();
        return 0;
    }

    di::Log::Info("starting DynamicIsland");

    di::App app(outcome.settings, configPath);
    if (!app.Create()) {
        di::Log::Error("the window could not be created; exiting");
        di::Log::Shutdown();
        return 1;
    }

    const int exitCode = app.Run();

    di::Log::Info("exiting with code " + std::to_string(exitCode));
    di::Log::Shutdown();
    return exitCode;
}
