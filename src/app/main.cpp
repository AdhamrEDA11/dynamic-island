// DynamicIsland - a phone-style dynamic island for the Windows desktop.
//
// Brings up the process, loads settings, guards against a second copy, shows the
// island and shuts down cleanly. The window itself lives in App; this file only
// decides the order things happen in.

#include <windows.h>
#include <objbase.h>

#include <cstddef>
#include <cwchar>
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

// --self-test drives the widget on this desktop, proves what it can and exits
// with a code per check. It never touches the settings file or the Run key.
constexpr wchar_t kSelfTestFlag[] = L"--self-test";

// --screens <folder> does the same drive without the checks and writes pictures
// of the running widget into <folder>, so CI can show the program itself.
constexpr wchar_t kScreensFlag[] = L"--screens";

bool HasSelfTestFlag(PWSTR commandLine) {
    if (commandLine == nullptr) {
        return false;
    }
    return std::wstring(commandLine).find(kSelfTestFlag) != std::wstring::npos;
}

// The folder after --screens, which is one word: quotes are stripped and the
// rest of the command line is ignored.
std::filesystem::path ScreensFolder(PWSTR commandLine) {
    if (commandLine == nullptr) {
        return {};
    }
    const std::wstring line = commandLine;
    const std::size_t at = line.find(kScreensFlag);
    if (at == std::wstring::npos) {
        return {};
    }

    std::wstring rest = line.substr(at + std::wcslen(kScreensFlag));
    const std::size_t start = rest.find_first_not_of(L" \t");
    if (start == std::wstring::npos) {
        return {};
    }
    rest = rest.substr(start);
    if (!rest.empty() && (rest.front() == L'"' || rest.front() == L'\'')) {
        const wchar_t quote = rest.front();
        rest.erase(rest.begin());
        const std::size_t end = rest.find(quote);
        if (end != std::wstring::npos) {
            rest = rest.substr(0, end);
        }
    } else {
        const std::size_t end = rest.find_first_of(L" \t");
        if (end != std::wstring::npos) {
            rest = rest.substr(0, end);
        }
    }
    return rest.empty() ? std::filesystem::path{} : std::filesystem::path(rest);
}

const char* DescribeLoadStatus(di::config::LoadStatus status) {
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
    UNREFERENCED_PARAMETER(showCommand);

    const std::filesystem::path screensFolder = ScreensFolder(commandLine);
    const bool screens = !screensFolder.empty();
    const bool selfTest = screens || HasSelfTestFlag(commandLine);

    const bool dpiAware = di::platform::EnablePerMonitorDpiAwareness();

    const std::filesystem::path logPath = di::config::DefaultLogPath();
    const std::filesystem::path configPath = di::config::DefaultConfigPath();

    // Open the log before anything else so a failure has somewhere to go, then
    // reopen it once the configured level is known.
    const bool logOpened = di::Log::Initialize(logPath, di::LogLevel::Info);

    if (!dpiAware) {
        di::Log::Warning("per-monitor DPI awareness is unavailable; the widget may look scaled");
    }

    // Direct2D, DirectWrite and the Windows Imaging Component all live on COM.
    // Apartment threading is enough for a single-window widget and keeps every
    // call on the thread that owns the window.
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(comResult)) {
        di::Log::Warning("COM could not be started (error " + std::to_string(comResult) + ")");
    }

    const auto outcome = selfTest ? di::config::LoadOutcome{} : di::config::Load(configPath);
    di::Log::Info(std::string(DescribeLoadStatus(outcome.status)) + " " + configPath.string());

    if (logOpened) {
        di::Log::Initialize(logPath, di::ParseLogLevel(outcome.settings.logging.level));
    }

    di::SingleInstance singleInstance;
    if (!selfTest && !singleInstance.Acquire(kInstanceMutex)) {
        di::Log::Info("another instance is already running; activating it and exiting");
        di::SingleInstance::ActivateExistingWindow(di::App::kWindowClass);
        di::Log::Shutdown();
        if (SUCCEEDED(comResult)) {
            CoUninitialize();
        }
        return 0;
    }

    di::Log::Info("starting DynamicIsland");

    // A self test runs against defaults and its own throwaway settings file, so
    // it exercises saving without touching the user's settings.
    std::filesystem::path selfTestConfig;
    if (selfTest) {
        selfTestConfig = std::filesystem::temp_directory_path() / "DynamicIsland-self-test" /
                         "config.json";
        std::error_code ignored;
        std::filesystem::remove(selfTestConfig, ignored);
    }

    // A corrupt settings file belongs to the user. Never replace it on exit.
    const auto writablePath = outcome.status == di::config::LoadStatus::ParseError
        ? std::filesystem::path{} : configPath;
    int exitCode = 1;
    {
        // Release the window, media workers and COM objects before shutdown.
        di::App app(selfTest ? di::config::Defaults() : outcome.settings,
                    selfTest ? selfTestConfig : writablePath, selfTest);
        if (app.Create()) {
            exitCode = screens ? app.RunScreens(screensFolder)
                               : (selfTest ? app.RunSelfTest() : app.Run());
        } else {
            di::Log::Error("the island could not be created; exiting");
        }
    }

    di::Log::Info("exiting with code " + std::to_string(exitCode));
    di::Log::Shutdown();
    if (SUCCEEDED(comResult)) {
        CoUninitialize();
    }
    return exitCode;
}
