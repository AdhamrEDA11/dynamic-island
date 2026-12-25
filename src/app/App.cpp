#include "app/App.h"

#include <windows.h>

#include <algorithm>
#include <string>

#include "app/Log.h"
#include "platform/Dpi.h"

namespace di {
namespace {

// Distance from the top edge of the work area, at 96 DPI.
constexpr int kTopMarginBaseline = 12;

}  // namespace

App::App(config::Settings settings, std::filesystem::path configPath)
    : settings_(std::move(settings)), configPath_(std::move(configPath)) {}

App::~App() {
    PersistSettings();

    if (background_ != nullptr) {
        DeleteObject(background_);
        background_ = nullptr;
    }
}

bool App::Create() {
    HINSTANCE instance = GetModuleHandleW(nullptr);

    background_ = CreateSolidBrush(RGB(24, 24, 28));
    if (background_ == nullptr) {
        Log::Error("could not create the window background brush");
        return false;
    }

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = &App::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kWindowClass;
    windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);

    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Log::Error("could not register the window class (error " + std::to_string(GetLastError()) + ")");
        return false;
    }

    // Size and margin are authored at 96 DPI and scaled for the current display.
    const unsigned int dpi = platform::DpiForWindow(nullptr);
    const int width = platform::ScaleForDpi(std::max(settings_.window.width, 1), dpi);
    const int height = platform::ScaleForDpi(std::max(settings_.window.height, 1), dpi);
    const int margin = platform::ScaleForDpi(kTopMarginBaseline, dpi);

    RECT workArea{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0) == FALSE) {
        workArea = RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }
    const int x = workArea.left + ((workArea.right - workArea.left) - width) / 2;
    const int y = workArea.top + margin;

    DWORD extendedStyle = WS_EX_TOOLWINDOW;  // keeps the widget out of the taskbar
    if (settings_.window.alwaysOnTop) {
        extendedStyle |= WS_EX_TOPMOST;
    }

    window_ = CreateWindowExW(extendedStyle, kWindowClass, kWindowTitle, WS_POPUP, x, y, width, height,
                              nullptr, nullptr, instance, this);
    if (window_ == nullptr) {
        Log::Error("could not create the window (error " + std::to_string(GetLastError()) + ")");
        return false;
    }

    ShowWindow(window_, SW_SHOWNOACTIVATE);
    UpdateWindow(window_);

    Log::Info("window created at " + std::to_string(x) + "," + std::to_string(y) + " size " +
              std::to_string(width) + "x" + std::to_string(height) + " at " + std::to_string(dpi) +
              " DPI (always on top: " + (settings_.window.alwaysOnTop ? "yes" : "no") + ")");
    return true;
}

int App::Run() {
    MSG message{};
    while (true) {
        const BOOL result = GetMessageW(&message, nullptr, 0, 0);
        if (result == -1) {
            Log::Error("the message loop failed (error " + std::to_string(GetLastError()) + ")");
            return 1;
        }
        if (result == 0) {
            return static_cast<int>(message.wParam);
        }

        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

LRESULT CALLBACK App::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* app = static_cast<App*>(createStruct->lpCreateParams);
        if (app != nullptr) {
            app->window_ = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        }
    }

    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (app != nullptr) {
        return app->HandleMessage(window, message, wParam, lParam);
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

LRESULT App::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_PAINT:
            Paint(window);
            return 0;

        case WM_ERASEBKGND:
            // Paint() fills the whole client area, so there is nothing to erase.
            return 1;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                DestroyWindow(window);
                return 0;
            }
            break;

        case WM_CLOSE:
            DestroyWindow(window);
            return 0;

        case WM_DESTROY:
            Log::Info("window destroyed; stopping the message loop");
            PersistSettings();
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

void App::Paint(HWND window) {
    PAINTSTRUCT paint{};
    HDC deviceContext = BeginPaint(window, &paint);
    if (deviceContext != nullptr) {
        RECT clientArea{};
        GetClientRect(window, &clientArea);

        if (background_ != nullptr) {
            FillRect(deviceContext, &clientArea, background_);
        }

        EndPaint(window, &paint);
    }
}

void App::PersistSettings() {
    if (settingsPersisted_) {
        return;
    }
    settingsPersisted_ = true;

    std::string error;
    if (config::Save(settings_, configPath_, &error)) {
        Log::Info("settings saved to " + configPath_.string());
    } else {
        Log::Error("could not save settings: " + error);
    }
}

}  // namespace di
