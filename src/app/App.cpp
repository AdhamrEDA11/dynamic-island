#include "app/App.h"

#include <windows.h>
#include <shellapi.h>
#include <wincodec.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "app/Log.h"
#include "notify/DemoSounds.h"
#include "notify/SoundFiles.h"
#include "notify/Toast.h"
#include "platform/Autostart.h"
#include "platform/SystemTheme.h"

namespace di {
namespace {

// Writes a WIC bitmap out as a PNG. The preview tool does the same thing; a
// screen copy is already straight alpha, so no conversion step is needed here.
bool EncodePngFile(IWICImagingFactory* imaging, IWICBitmapSource* source,
                   const std::wstring& path) {
    Com<IWICStream> stream;
    if (FAILED(imaging->CreateStream(stream.Put())) ||
        FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) {
        return false;
    }

    Com<IWICBitmapEncoder> encoder;
    if (FAILED(imaging->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.Put())) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) {
        return false;
    }

    Com<IWICBitmapFrameEncode> frame;
    Com<IPropertyBag2> properties;
    if (FAILED(encoder->CreateNewFrame(frame.Put(), properties.Put())) ||
        FAILED(frame->Initialize(properties.Get()))) {
        return false;
    }

    UINT width = 0;
    UINT height = 0;
    if (FAILED(source->GetSize(&width, &height)) || FAILED(frame->SetSize(width, height))) {
        return false;
    }

    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&format))) {
        return false;
    }
    if (FAILED(frame->WriteSource(source, nullptr)) || FAILED(frame->Commit())) {
        return false;
    }
    return SUCCEEDED(encoder->Commit());
}

constexpr UINT_PTR kAnimationTimerId = 1;
constexpr UINT_PTR kClockTimerId = 2;
constexpr UINT_PTR kMediaTimerId = 3;
constexpr UINT kAnimationIntervalMs = 16;
constexpr UINT kClockIntervalMs = 20000;
// While the panel is open the sessions are re-read on a slow timer as well as on
// Windows' own events, so a position that no app bothers to announce still moves.
constexpr UINT kMediaIntervalMs = 2000;

// The tray icon posts this to the island window; the low word of lParam carries
// the mouse message that triggered it.
constexpr UINT kTrayMessage = WM_APP + 1;
// Posted by the media source's notifier, from whichever thread Windows used.
constexpr UINT kMediaMessage = WM_APP + 2;

constexpr int kTrayToggle = 1001;
// The theme menu: one id per skin, one for the light switch, one per accent.
constexpr int kTraySkinBase = 1100;
constexpr int kTrayLightSurface = 1200;
constexpr int kTrayAccentBase = 1300;


constexpr int kTraySettings = 1002;
// Kept apart from kTraySettings: the menu opens the screen, this opens the file.
constexpr int kTrayOpenFile = 1012;
constexpr int kTrayStartWithWindows = 1003;
constexpr int kTrayAdhanSound = 1005;
constexpr int kTraySilentMode = 1006;
constexpr int kTrayTestAdhan = 1007;
constexpr int kTrayExit = 1004;

constexpr int kDragThresholdPx = 4;

// "0x00080188" for the log.
std::string Hex(unsigned long value) {
    char buffer[16] = {};
    std::snprintf(buffer, sizeof(buffer), "0x%08lX", value);
    return buffer;
}

prayer::AsrSchool AsrFromKey(const std::string& key) {
    return key == "hanafi" ? prayer::AsrSchool::Hanafi : prayer::AsrSchool::Standard;
}

prayer::HighLatitudeRule HighLatitudeFromKey(const std::string& key) {
    if (key == "none") {
        return prayer::HighLatitudeRule::None;
    }
    if (key == "middle_of_the_night") {
        return prayer::HighLatitudeRule::MiddleOfTheNight;
    }
    if (key == "one_seventh") {
        return prayer::HighLatitudeRule::OneSeventh;
    }
    return prayer::HighLatitudeRule::AngleBased;
}

std::string Narrow(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int length =
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) {
        return {};
    }
    std::string narrow(static_cast<size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, narrow.data(), length, nullptr, nullptr);
    return narrow;
}

}  // namespace

App::App(config::Settings settings, std::filesystem::path configPath, bool selfTest)
    : settings_(std::move(settings)),
      configPath_(std::move(configPath)),
      selfTest_(selfTest) {}

App::~App() {
    // Stop listening before anything it could report into goes away.
    mediaSource_.Stop();

    if (mediaTimer_ != 0 && window_ != nullptr) {
        KillTimer(window_, kMediaTimerId);
        mediaTimer_ = 0;
    }
    if (clockTimer_ != 0 && window_ != nullptr) {
        KillTimer(window_, kClockTimerId);
        clockTimer_ = 0;
    }
    if (animationTimer_ != 0 && window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
        animationTimer_ = 0;
    }

    tray_.Remove();
    surface_.Release();
    renderer_.Release();
}

double App::NowSeconds() {
    LARGE_INTEGER frequency{};
    LARGE_INTEGER counter{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);
    if (frequency.QuadPart == 0) {
        return static_cast<double>(GetTickCount64()) / 1000.0;
    }
    return static_cast<double>(counter.QuadPart) / static_cast<double>(frequency.QuadPart);
}

bool App::InitializeGraphics() {
    if (!renderer_.Initialize()) {
        Log::Error("Direct2D or DirectWrite could not be started");
        return false;
    }

    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory,
                                reinterpret_cast<void**>(imaging_.Put())))) {
        Log::Error("the Windows Imaging Component could not be started");
        return false;
    }

    if (!surface_.Initialize(renderer_.Factory(), imaging_.Get())) {
        Log::Error("the layered drawing surface could not be created");
        return false;
    }

    ApplyTheme();
    metrics_ = ui::MetricsFromSettings(settings_);
    // Older configs could request a panel smaller than its fixed-size controls.
    metrics_.expandedWidth = std::max(metrics_.expandedWidth, 384.0f);
    metrics_.expandedHeight = std::max(metrics_.expandedHeight, ui::panel::kRequiredHeight);

    // A cover that will not decode is reported back to the cache, so the island
    // stops asking for that picture.
    renderer_.SetArtworkFailureHandler([this](const std::string& key) {
        if (mediaController_) {
            mediaController_->MarkArtworkUndecodable(key);
        }
    });
    return true;
}

bool App::Create() {
    if (!InitializeGraphics()) {
        return false;
    }

    monitors_ = platform::EnumerateMonitors();
    if (monitors_.empty()) {
        Log::Error("no monitor was reported; the island has nowhere to sit");
        return false;
    }

    ResolveMonitorForStartup();
    ApplySavedPlacement();

    if (!CreateIslandWindow()) {
        return false;
    }

    // The first frame sets the real size and position; the window starts hidden
    // so it never flashes at the wrong place.
    progress_ = ui::Progress(0.0f);
    ApplyReminderSettings();
    RefreshPrayerTimes();
    clockText_ = CurrentClockText();
    RenderFrame();
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    UpdateWindow(window_);

    AddTrayIcon();
    RegisterNotificationIdentity();

    // Media sessions. The notifier may fire from any thread, so it only posts a
    // message; the sessions themselves are read on the window's thread.
    mediaController_ = std::make_unique<media::MediaController>(mediaSource_);
    mediaSource_.SetNotifier([this] { mediaNotifier_.Notify(); });
    mediaNotifier_.SetHandler([this] {
        if (window_ != nullptr) {
            PostMessageW(window_, kMediaMessage, 0, 0);
        }
    });
    mediaSource_.Start();
    mediaController_->Refresh();

    // The settings file is the source of truth for autostart; the registry is
    // brought in line with it, which also repairs a moved executable. A self test
    // never touches the machine.
    if (!selfTest_ && !configPath_.empty() &&
        settings_.startup.startWithWindows != platform::IsStartWithWindowsEnabled()) {
        SetStartWithWindows(settings_.startup.startWithWindows);
    }

    LoadSoundFiles();
    clockTimer_ = SetTimer(window_, kClockTimerId, kClockIntervalMs, nullptr);

    const platform::MonitorInfo& monitor = monitors_[static_cast<size_t>(monitorIndex_)];
    Log::Info("island ready on " + monitor.deviceName + " at " + std::to_string(dpi_) +
              " DPI, pill " + std::to_string(static_cast<int>(metrics_.collapsedWidth)) + "x" +
              std::to_string(static_cast<int>(metrics_.collapsedHeight)) + " DIP, panel " +
              std::to_string(static_cast<int>(metrics_.expandedWidth)) + "x" +
              std::to_string(static_cast<int>(metrics_.expandedHeight)) + " DIP, font " +
              Narrow(renderer_.FontFamily()));
    return true;
}

bool App::CreateIslandWindow() {
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = &App::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kWindowClass;
    windowClass.hIcon = static_cast<HICON>(platform::CreateIslandIcon(32));
    windowClass.hIconSm = static_cast<HICON>(platform::CreateIslandIcon(16));

    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Log::Error("could not register the window class (error " +
                   std::to_string(GetLastError()) + ")");
        return false;
    }

    DWORD extendedStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW;  // no taskbar entry, no Alt-Tab
    if (settings_.window.alwaysOnTop) {
        extendedStyle |= WS_EX_TOPMOST;
    }

    window_ = CreateWindowExW(extendedStyle, kWindowClass, kWindowTitle, WS_POPUP, 0, 0, 1, 1,
                              nullptr, nullptr, instance, this);
    if (window_ == nullptr) {
        Log::Error("could not create the island window (error " + std::to_string(GetLastError()) +
                   ")");
        return false;
    }

    // The styles decide whether the window can take a click at all, so they are
    // logged once at startup: a report of "it does not drag" starts here.
    const LONG_PTR actualStyle = GetWindowLongPtrW(window_, GWL_STYLE);
    const LONG_PTR actualExtendedStyle = GetWindowLongPtrW(window_, GWL_EXSTYLE);
    Log::Info("island window created: style " + Hex(static_cast<unsigned long>(actualStyle)) +
              ", extended style " + Hex(static_cast<unsigned long>(actualExtendedStyle)));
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
        case WM_PAINT: {
            // The island has no GDI painting: the frame is already on screen
            // through the layered window. Validating the region is enough.
            PAINTSTRUCT paint{};
            BeginPaint(window, &paint);
            EndPaint(window, &paint);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_MOUSEMOVE:
            // A move counts as a drag whenever this window holds the mouse, not
            // only once a drag has been recognised: the recognition happens
            // inside DragToCursor, so asking "am I dragging" first would mean the
            // drag could never begin.
            if (GetCapture() == window) {
                DragToCursor();
            } else if (settingsOpen_) {
                POINT cursor{};
                RECT windowRect{};
                if (GetCursorPos(&cursor) != FALSE && GetWindowRect(window_, &windowRect) != FALSE) {
                    const float scale = static_cast<float>(dpi_) / 96.0f;
                    const ui::Frame frame = BuildSettingsFrame();
                    const ui::SettingsHit hit = ui::HitTestSettings(
                        frame.settingsLayout,
                        ui::Point{static_cast<float>(cursor.x - windowRect.left) / scale,
                                  static_cast<float>(cursor.y - windowRect.top) / scale});
                    if (hit.row != settingsHover_) {
                        settingsHover_ = hit.row;
                        RenderFrame();
                    }
                }
            } else {
                if (!hovered_) {
                    OnMouseEnter();
                }
                const auto island = ui::ComputeIslandLayout(metrics_, progress_.Value());
                const float scale = static_cast<float>(dpi_) / 96.0f;
                const float x = static_cast<short>(LOWORD(lParam)) / scale;
                const float y = static_cast<short>(HIWORD(lParam)) / scale;
                const auto over = [&](const ui::Rect& button) {
                    return progress_.Value() >= 0.99f && x >= button.left &&
                        x <= button.right && y >= button.top && y <= button.bottom;
                };
                const bool hot = over(ui::SettingsButton(island));
                if (hot || (mediaController_ && !mediaController_->HasSessions() &&
                            over(ui::DemosButton(island)))) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                }
                if (hot != settingsHot_) {
                    settingsHot_ = hot;
                    RenderFrame();
                }
            }
            return 0;

        case WM_MOUSEWHEEL:
            if (settingsOpen_ && !settingsMap_) {
                const auto layout = BuildSettingsFrame().settingsLayout;
                const float steps = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
                settingsScroll_ = ui::ClampScroll(ui::ClampScroll(settingsScroll_, layout) -
                    steps * ui::settings::kWheelStep, layout);
                settingsHover_ = -1;
                RenderFrame();
                return 0;
            }
            break;

        case WM_MOUSELEAVE:
            trackingLeave_ = false;
            if (GetCapture() != window) {
                OnMouseLeave();
            }
            return 0;

        case WM_LBUTTONDOWN:
            if (settingsOpen_) {
                POINT cursor{};
                RECT windowRect{};
                if (GetCursorPos(&cursor) != FALSE && GetWindowRect(window_, &windowRect) != FALSE) {
                    const float scale = static_cast<float>(dpi_) / 96.0f;
                    settingsPressed_ = settingsHover_;
                    HandleSettingsClick(static_cast<float>(cursor.x - windowRect.left) / scale,
                                        static_cast<float>(cursor.y - windowRect.top) / scale);
                }
                return 0;
            }
            OnLeftButtonDown();
            return 0;

        case WM_LBUTTONUP:
            if (settingsOpen_) {
                settingsPressed_ = -1;
                RenderFrame();
                return 0;
            }
            // A down on Close can replace the entire window before button-up.
            if (GetCapture() == window) {
                OnLeftButtonUp();
            }
            return 0;

        case WM_RBUTTONUP:
            // The same menu the tray icon opens, on the island itself: the tray
            // icon is not always there to click.
            ShowTrayMenu();
            return 0;

        case WM_CAPTURECHANGED:
            if (dragging_) {
                EndDrag();
            }
            return 0;

        case WM_TIMER:
            if (wParam == kAudioTimerId) {
                CheckAudio();
                return 0;
            }
            if (wParam == kAnimationTimerId) {
                OnAnimationTick();
                return 0;
            }
            if (wParam == kClockTimerId) {
                OnClockTick();
                return 0;
            }
            if (wParam == kMediaTimerId) {
                OnMediaChanged();
                return 0;
            }
            break;

        case kMediaMessage:
            mediaNotifier_.Acknowledge();
            OnMediaChanged();
            return 0;

        case WM_KEYDOWN:
            if (settingsOpen_) {
                if (HandleSettingsKey(static_cast<unsigned int>(wParam))) {
                    return 0;
                }
                break;
            }
            // Ctrl and the comma, the shortcut every settings window answers to.
            if (wParam == VK_OEM_COMMA && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                OpenSettings();
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                // Escape closes the panel but never the widget: quitting lives in
                // the tray menu, where it cannot happen by accident.
                if (pinned_) {
                    pinned_ = false;
                    UpdateExpansionState();
                }
                return 0;
            }
            break;

        case WM_DPICHANGED: {
            const unsigned int dpi = HIWORD(wParam);
            OnDpiChanged(dpi);
            return 0;
        }

        case WM_DISPLAYCHANGE:
            OnDisplayChanged();
            return 0;

        case WM_TIMECHANGE:
            OnClockTick();
            return 0;

        case WM_POWERBROADCAST:
            if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
                OnResume();
            }
            break;

        case WM_SETTINGCHANGE:
            if (wParam == SPI_SETWORKAREA) {
                OnDisplayChanged();
            }
            break;

        case kTrayMessage:
            switch (LOWORD(lParam)) {
                case WM_LBUTTONUP:
                case WM_LBUTTONDBLCLK:
                    ToggleVisibility();
                    return 0;
                case WM_RBUTTONUP:
                case WM_CONTEXTMENU:
                    ShowTrayMenu();
                    return 0;
                default:
                    return 0;
            }

        case WM_CLOSE:
            DestroyWindow(window);
            return 0;

        case WM_DESTROY:
            StopPreview();
            Log::Info("the island is closing");
            tray_.Remove();
            mediaSource_.Stop();
            if (mediaTimer_ != 0) {
                KillTimer(window, kMediaTimerId);
                mediaTimer_ = 0;
            }
            if (clockTimer_ != 0) {
                KillTimer(window, kClockTimerId);
                clockTimer_ = 0;
            }
            if (animationTimer_ != 0) {
                KillTimer(window, kAnimationTimerId);
                animationTimer_ = 0;
            }
            PersistSettings();
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

float App::ScreenDipWidth() const {
    return settingsOpen_ ? ui::settings::kWidth + 2.0f * metrics_.shadowPadding
                         : ui::WindowDipWidth(metrics_, progress_.Value());
}

float App::ScreenDipHeight() const {
    if (settingsMap_) {
        return ui::map::kTotalHeight + 2.0f * metrics_.shadowPadding;
    }
    return settingsOpen_ ? SettingsHeight() + 2.0f * metrics_.shadowPadding
                         : ui::WindowDipHeight(metrics_, progress_.Value());
}

ui::Frame App::BuildSettingsFrame() const {
    ui::Frame frame;
    const float padding = metrics_.shadowPadding;
    const float height = SettingsHeight();
    frame.layout.shape = ui::Rect{padding, padding, padding + ui::settings::kWidth,
                                  padding + height};
    frame.layout.cornerRadius = 24.0f;
    frame.layout.expandedContent = 1.0f;
    frame.layout.collapsedContent = 0.0f;
    frame.layout.progress = 1.0f;
    frame.theme = theme_;
    frame.skinKey = settings_.theme.skin;
    frame.lightSurface = settings_.theme.light;
    frame.accentHue = settings_.theme.accentHue;
    frame.settingsOpen = true;
    frame.settings = &settingsModel_;
    frame.settingsFocus = settingsModel_.Focus();
    frame.previewId = previewId_;
    frame.settingsStatus = settingsStatus_;
    frame.settingsHover = settingsHover_;
    frame.settingsPressed = settingsPressed_;
    frame.settingsLayout =
        ui::ComputeSettingsLayout(settingsModel_, frame.layout.shape, settingsScroll_);
    frame.mapOpen = settingsMap_;
    frame.map = mapView_;
    frame.mapLatitude = settings_.prayer.latitude;
    frame.mapLongitude = settings_.prayer.longitude;
    return frame;
}

ui::Frame App::BuildFrame() const {
    if (settingsOpen_) {
        return BuildSettingsFrame();
    }

    ui::Frame frame;
    frame.layout = ui::ComputeIslandLayout(metrics_, progress_.Value());
    frame.theme = theme_;
    frame.hovered = hovered_;
    frame.settingsHot = settingsHot_;
    frame.skinKey = settings_.theme.skin;
    frame.lightSurface = settings_.theme.light;
    frame.accentHue = settings_.theme.accentHue;
    if (!clockText_.empty()) {
        frame.clock = clockText_;
    }
    if (mediaController_ && frame.layout.expandedContent > 0.0f) {
        frame.media = ui::BuildMediaView(*mediaController_);
    }

    // The pill counts down to the next prayer, and the panel lists the day.
    frame.prayer =
        ui::BuildPrayerView(prayerToday_, prayerTomorrow_, prayerSettings_, LocalHours());
    return frame;
}

void App::RenderFrame() {
    if (window_ == nullptr || monitorIndex_ < 0 || monitors_.empty()) {
        return;
    }

    const auto& monitor = monitors_[static_cast<size_t>(monitorIndex_)];
    const float scale = static_cast<float>(dpi_) / 96.0f;

    const int windowWidth =
        std::max(1, static_cast<int>(std::lround(ScreenDipWidth() * scale)));
    const int windowHeight =
        std::max(1, static_cast<int>(std::lround(ScreenDipHeight() * scale)));

    const int padding = static_cast<int>(std::lround(metrics_.shadowPadding * scale));

    int originX = 0;
    int originY = 0;
    if (dragging_) {
        originX = dragOrigin_.x;
        originY = dragOrigin_.y;
    } else {
        // The pill's centre is the anchor, so the panel grows evenly to both
        // sides and the island keeps its place through the animation.
        const int shapeWidth = std::max(1, windowWidth - 2 * padding);
        const int shapeLeft = monitor.workLeft +
                              static_cast<int>(std::lround(placement_.centerX * scale)) -
                              shapeWidth / 2;
        const int shapeTop = monitor.workTop + static_cast<int>(std::lround(placement_.top * scale));
        originX = shapeLeft - padding;
        originY = shapeTop - padding;
        if (settingsOpen_) {
            // Move only the settings surface. Closing returns to the saved anchor.
            originX = std::clamp(originX, monitor.workLeft - padding,
                std::max(monitor.workLeft - padding, monitor.workRight - windowWidth + padding));
            originY = std::clamp(originY, monitor.workTop - padding,
                std::max(monitor.workTop - padding, monitor.workBottom - windowHeight + padding));
        }
    }

    if (!surface_.Resize(windowWidth, windowHeight, dpi_)) {
        if (!presentFailed_) {
            Log::Error("the island's drawing surface could not be created at " +
                       std::to_string(windowWidth) + "x" + std::to_string(windowHeight));
            presentFailed_ = true;
        }
        return;
    }

    ID2D1RenderTarget* target = surface_.Target();
    target->BeginDraw();
    renderer_.Draw(target, BuildFrame());
    const HRESULT drawResult = target->EndDraw();
    if (FAILED(drawResult)) {
        if (!presentFailed_) {
            Log::Error("drawing the island failed (error " + std::to_string(drawResult) + ")");
            presentFailed_ = true;
        }
        surface_.Release();
        surface_.Initialize(renderer_.Factory(), imaging_.Get());
        return;
    }

    if (!surface_.Present(window_, originX, originY) && !presentFailed_) {
        Log::Error("the island could not be shown (error " + std::to_string(GetLastError()) + ")");
        presentFailed_ = true;
    }
}

void App::UpdateExpansionState() {
    if (settingsOpen_) {
        return;
    }
    const float target = (hovered_ || pinned_) ? 1.0f : 0.0f;
    if (progress_.IsSettled() && std::abs(progress_.Target() - target) < 1e-4f) {
        return;
    }
    progress_.SetTarget(target, NowSeconds());
    StartAnimationTimer();

    // Nothing in the panel needs re-reading while it is a pill.
    if (target > 0.0f) {
        StartMediaTimer();
    } else {
        StopMediaTimer();
    }
}

void App::StartAnimationTimer() {
    if (animationTimer_ == 0 && window_ != nullptr) {
        animationTimer_ = SetTimer(window_, kAnimationTimerId, kAnimationIntervalMs, nullptr);
    }
}

void App::OnAnimationTick() {
    progress_.Advance(NowSeconds());
    RenderFrame();

    if (progress_.IsSettled() && animationTimer_ != 0 && window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
        animationTimer_ = 0;
    }
}

void App::OnMouseEnter() {
    hovered_ = true;
    if (!trackingLeave_) {
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = window_;
        if (TrackMouseEvent(&track) != FALSE) {
            trackingLeave_ = true;
        }
    }
    UpdateExpansionState();
}

void App::OnMouseLeave() {
    if (settingsHot_ || settingsHover_ >= 0) {
        settingsHot_ = false;
        settingsHover_ = -1;
        RenderFrame();
    }
    if (hovered_) {
        hovered_ = false;
        UpdateExpansionState();
    }
}

void App::OnLeftButtonDown() {
    const HWND captured = SetCapture(window_);
    // SetCapture returns the window that had the capture before, which is null
    // when nobody did; it fails only when the window cannot take it.
    if (GetCapture() != window_) {
        Log::Warning("the mouse could not be captured; dragging will not work");
    } else {
        Log::Debug(std::string("left button down; capture taken (previous ") +
                   (captured == nullptr ? "none" : "another window") + ")");
    }

    dragStart_ = POINT{};
    GetCursorPos(&dragStart_);

    RECT windowRect{};
    if (GetWindowRect(window_, &windowRect) != FALSE) {
        dragWindowOrigin_ = POINT{windowRect.left, windowRect.top};
        dragOrigin_ = dragWindowOrigin_;
    }

    dragMoved_ = false;
    dragMoveCount_ = 0;
}

void App::OnLeftButtonUp() {
    // Read this before releasing the capture: releasing it sends
    // WM_CAPTURECHANGED, which ends the drag and clears the flag.
    const bool wasDragging = dragMoved_;

    if (GetCapture() == window_) {
        ReleaseCapture();
    }

    if (!wasDragging) {
        // A press on a control acts on it; anywhere else the click pins the panel
        // open, so it stays up while the pointer moves away.
        if (!HandlePanelClick()) {
            pinned_ = !pinned_;
            UpdateExpansionState();
        }
    }

    EndDrag();
}

void App::DragToCursor() {
    POINT cursor{};
    if (GetCursorPos(&cursor) == FALSE) {
        return;
    }

    const int dx = cursor.x - dragStart_.x;
    const int dy = cursor.y - dragStart_.y;

    if (!dragMoved_ && (std::abs(dx) > kDragThresholdPx || std::abs(dy) > kDragThresholdPx)) {
        dragMoved_ = true;
        dragging_ = true;
        SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
        Log::Info("drag started at " + std::to_string(dragStart_.x) + "," +
                  std::to_string(dragStart_.y));
    }

    // One line per thirty moves rather than one per move: enough to see that the
    // mouse is arriving without filling the log.
    if (dragMoved_ && (++dragMoveCount_ % 30) == 0) {
        Log::Debug("dragging: " + std::to_string(dragMoveCount_) + " moves, offset " +
                   std::to_string(dx) + "," + std::to_string(dy));
    }

    if (!dragMoved_) {
        return;
    }

    // Follow the cursor, then keep the shape inside the monitor it is over.
    const int index = platform::MonitorIndexForWindow(window_, monitors_);
    if (index >= 0 && index != monitorIndex_) {
        monitorIndex_ = index;
        dpi_ = monitors_[static_cast<size_t>(index)].dpi;
    }
    const auto& monitor = monitors_[static_cast<size_t>(std::max(monitorIndex_, 0))];

    const float scale = static_cast<float>(dpi_) / 96.0f;
    const int padding = static_cast<int>(std::lround(metrics_.shadowPadding * scale));
    const int shapeWidth =
        static_cast<int>(std::lround(ScreenDipWidth() * scale)) - 2 * padding;
    const int shapeHeight =
        static_cast<int>(std::lround(ScreenDipHeight() * scale)) - 2 * padding;

    int originX = dragWindowOrigin_.x + dx;
    int originY = dragWindowOrigin_.y + dy;

    originX = std::clamp(originX, monitor.workLeft - padding,
                         std::max(monitor.workLeft - padding,
                                  monitor.workRight - shapeWidth - padding));
    originY = std::clamp(originY, monitor.workTop - padding,
                         std::max(monitor.workTop - padding,
                                  monitor.workBottom - shapeHeight - padding));

    if (originX != dragOrigin_.x || originY != dragOrigin_.y) {
        dragOrigin_ = POINT{originX, originY};
        RenderFrame();
    }
}

void App::EndDrag() {
    if (dragging_ && dragMoved_) {
        SavePlacementFromWindow();
        Log::Info("drag finished after " + std::to_string(dragMoveCount_) + " moves");
    }
    dragging_ = false;
    dragMoved_ = false;
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
}

void App::OnDpiChanged(unsigned int dpi) {
    if (dpi == 0 || dpi == dpi_) {
        return;
    }

    Log::Info("the island moved to a " + std::to_string(dpi) + " DPI display");
    dpi_ = dpi;
    ResolveMonitorForWindow();

    if (!dragging_) {
        ApplySavedPlacement();
    }
    RenderFrame();
}

void App::OnDisplayChanged() {
    const std::string previousMonitor =
        (monitorIndex_ >= 0 && monitorIndex_ < static_cast<int>(monitors_.size()))
            ? monitors_[static_cast<size_t>(monitorIndex_)].deviceName
            : std::string{};

    monitors_ = platform::EnumerateMonitors();
    if (monitors_.empty()) {
        Log::Warning("no monitor is attached any more; keeping the last placement");
        return;
    }

    if (monitorIndex_ < 0 || monitorIndex_ >= static_cast<int>(monitors_.size()) ||
        monitors_[static_cast<size_t>(monitorIndex_)].deviceName != previousMonitor) {
        monitorIndex_ = platform::SelectMonitorIndex(
            monitors_, settings_.window.position.saved ? settings_.window.position.monitor
                                                       : std::string{});
        if (monitorIndex_ < 0) {
            monitorIndex_ = 0;
        }
        dpi_ = monitors_[static_cast<size_t>(monitorIndex_)].dpi;
        Log::Info("displays changed; the island moved to " +
                  monitors_[static_cast<size_t>(monitorIndex_)].deviceName);
    }

    if (!dragging_) {
        ClampPlacementToMonitor();
    }
    RenderFrame();
}

void App::ResolveMonitorForStartup() {
    monitorIndex_ = platform::SelectMonitorIndex(
        monitors_, settings_.window.position.saved ? settings_.window.position.monitor : std::string{});
    if (monitorIndex_ < 0) {
        monitorIndex_ = 0;
    }
    dpi_ = monitors_[static_cast<size_t>(monitorIndex_)].dpi;
}

void App::ResolveMonitorForWindow() {
    const int index = platform::MonitorIndexForWindow(window_, monitors_);
    if (index >= 0) {
        monitorIndex_ = index;
    }
}

void App::ApplySavedPlacement() {
    if (monitorIndex_ < 0 || monitors_.empty()) {
        return;
    }

    const auto& monitor = monitors_[static_cast<size_t>(monitorIndex_)];
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const int workWidth = static_cast<int>(std::lround(monitor.WorkWidth() / scale));
    const int workHeight = static_cast<int>(std::lround(monitor.WorkHeight() / scale));

    ui::Placement placement;
    if (settings_.window.position.saved) {
        placement.centerX = settings_.window.position.centerX;
        placement.top = settings_.window.position.top;
    } else {
        placement = ui::DefaultPlacement(metrics_, workWidth, workHeight);
    }

    placement_ = ui::ClampPlacement(placement, metrics_, workWidth, workHeight);
}

void App::ClampPlacementToMonitor() {
    if (monitorIndex_ < 0 || monitors_.empty()) {
        return;
    }

    const auto& monitor = monitors_[static_cast<size_t>(monitorIndex_)];
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const int workWidth = static_cast<int>(std::lround(monitor.WorkWidth() / scale));
    const int workHeight = static_cast<int>(std::lround(monitor.WorkHeight() / scale));

    placement_ = ui::ClampPlacement(placement_, metrics_, workWidth, workHeight);
}

void App::SavePlacementFromWindow() {
    if (window_ == nullptr || monitorIndex_ < 0 || monitors_.empty()) {
        return;
    }

    RECT windowRect{};
    if (GetWindowRect(window_, &windowRect) == FALSE) {
        return;
    }

    const auto& monitor = monitors_[static_cast<size_t>(monitorIndex_)];
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const int padding = static_cast<int>(std::lround(metrics_.shadowPadding * scale));
    const int shapeWidth =
        static_cast<int>(std::lround(ui::WindowDipWidth(metrics_, progress_.Value()) * scale)) -
        2 * padding;

    ui::Placement placement;
    placement.centerX = static_cast<int>(
        std::lround((windowRect.left + padding + shapeWidth / 2 - monitor.workLeft) / scale));
    placement.top =
        static_cast<int>(std::lround((windowRect.top + padding - monitor.workTop) / scale));

    const int workWidth = static_cast<int>(std::lround(monitor.WorkWidth() / scale));
    const int workHeight = static_cast<int>(std::lround(monitor.WorkHeight() / scale));
    placement_ = ui::ClampPlacement(placement, metrics_, workWidth, workHeight);

    settings_.window.position.saved = true;
    settings_.window.position.centerX = placement_.centerX;
    settings_.window.position.top = placement_.top;
    settings_.window.position.monitor = monitor.deviceName;
    PersistSettings();

    Log::Info("island position saved: " + std::to_string(placement_.centerX) + "," +
              std::to_string(placement_.top) + " DIP on " + monitor.deviceName);
}

void App::RegisterNotificationIdentity() {
    wchar_t modulePath[MAX_PATH] = {};
    const bool havePath = GetModuleFileNameW(nullptr, modulePath, MAX_PATH) != 0;
    notify::RegisterIdentity(L"Dynamic Island", havePath ? std::wstring(modulePath) : std::wstring{});
}

void App::Notify(const std::wstring& title, const std::wstring& text) {
    if (!toastChecked_) {
        toastChecked_ = true;
        toastUsable_ = notify::ToastAvailable();
        Log::Info(std::string("notifications: Windows says ") + notify::ToastSettingName() +
                  (toastUsable_ ? "; reminders go through Windows toasts"
                                : "; reminders use the tray balloon"));
    }

    if (toastUsable_ && notify::ShowToast(title, text)) {
        return;
    }
    tray_.ShowBalloon(title, text);
}

void App::AddTrayIcon() {
    if (tray_.Add(window_, kTrayMessage, L"Dynamic Island")) {
        Log::Info("tray icon added");
    } else {
        // The usual cause is Explorer not being ready yet after a sign-in; the
        // widget keeps running and the panel's own menu still works.
        Log::Warning("the tray icon could not be added (Shell_NotifyIcon error " +
                     std::to_string(GetLastError()) + "); the widget still runs");
    }
}

void App::ApplyTheme() {
    // A skin name that is not one of ours falls back to the first; saying so in
    // the log is the difference between "the theme does nothing" and a typo in a
    // settings file being visible.
    bool knownSkin = false;
    for (const ui::Skin& skin : ui::AllSkins()) {
        if (settings_.theme.skin == skin.key) {
            knownSkin = true;
            break;
        }
    }
    if (!knownSkin) {
        Log::Warning("unknown theme skin '" + settings_.theme.skin + "'; using the first one");
    }

    ui::ThemeRequest request;
    request.skin = settings_.theme.skin;
    request.light = settings_.theme.light;
    request.accentHue = settings_.theme.accentHue;
    theme_ = platform::ThemeForSystem(request);
    Log::Info("theme: skin " + settings_.theme.skin +
              (settings_.theme.light ? ", light surface" : ", dark surface") +
              (settings_.theme.accentHue < 0.0
                   ? ", system accent"
                   : ", accent hue " + std::to_string(static_cast<int>(settings_.theme.accentHue))));
}

HMENU App::BuildMenu() {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return nullptr;
    }

    const bool visible = IsWindowVisible(window_) != FALSE;

    AppendMenuW(menu, MF_STRING, kTrayToggle, visible ? L"Hide the island" : L"Show the island");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTraySettings, L"Settings\u2026\tCtrl+,");
    AppendMenuW(menu, MF_STRING, kTrayOpenFile, L"Open the settings file");

    // Theme: the skins, the light switch and the accent, all applied at once and
    // remembered in the settings file.
    HMENU themeMenu = CreatePopupMenu();
    if (themeMenu != nullptr) {
        const std::vector<ui::Skin>& skins = ui::AllSkins();
        for (std::size_t i = 0; i < skins.size(); ++i) {
            const UINT flags = MF_STRING | (settings_.theme.skin == skins[i].key ? MF_CHECKED : 0);
            AppendMenuW(themeMenu, flags, static_cast<UINT_PTR>(kTraySkinBase) + i, skins[i].name);
        }
        AppendMenuW(themeMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(themeMenu, MF_STRING | (settings_.theme.light ? MF_CHECKED : 0), kTrayLightSurface,
                    L"Light surface");

        HMENU accentMenu = CreatePopupMenu();
        if (accentMenu != nullptr) {
            const std::vector<ui::AccentChoice>& accents = ui::AllAccents();
            for (std::size_t i = 0; i < accents.size(); ++i) {
                const bool chosen = (settings_.theme.accentHue < 0.0) == (accents[i].hue < 0.0) &&
                                    (accents[i].hue < 0.0 ||
                                     std::abs(settings_.theme.accentHue - accents[i].hue) < 1.0);
                AppendMenuW(accentMenu, MF_STRING | (chosen ? MF_CHECKED : 0),
                            static_cast<UINT_PTR>(kTrayAccentBase) + i, accents[i].name);
            }
            AppendMenuW(themeMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(accentMenu), L"Accent colour");
        }

        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(themeMenu), L"Theme");
    }
    AppendMenuW(menu, MF_STRING | (platform::IsStartWithWindowsEnabled() ? MF_CHECKED : MF_UNCHECKED),
                kTrayStartWithWindows, L"Start with Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (settings_.adhan.sound ? MF_CHECKED : MF_UNCHECKED), kTrayAdhanSound,
                L"Adhan sound");
    AppendMenuW(menu, MF_STRING | (settings_.adhan.silentMode ? MF_CHECKED : MF_UNCHECKED),
                kTraySilentMode, L"Silent mode");
    AppendMenuW(menu, MF_STRING, kTrayTestAdhan,
                previewId_.empty() ? L"Test the adhan" : L"Stop preview");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTrayExit, L"Exit");

    return menu;
}

void App::ShowTrayMenu() {
    HMENU menu = BuildMenu();
    if (menu == nullptr) {
        return;
    }

    POINT cursor{};
    GetCursorPos(&cursor);

    // Without this the menu stays on screen after the user clicks elsewhere.
    SetForegroundWindow(window_);

    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                                       cursor.x, cursor.y, 0, window_, nullptr);
    DestroyMenu(menu);

    if (command != 0) {
        HandleTrayCommand(command);
        if (settingsOpen_ && command != kTrayExit) {
            settingsModel_.Refresh(settings_);
            RenderFrame();
        }
    }
}

void App::HandleTrayCommand(int command) {
    switch (command) {
        case kTrayToggle:
            ToggleVisibility();
            break;

        case kTraySettings:
            OpenSettings();
            break;

        case kTrayOpenFile:
            OpenSettingsFile();
            break;

        case kTrayStartWithWindows:
            SetStartWithWindows(!platform::IsStartWithWindowsEnabled());
            break;

        case kTrayLightSurface:
            settings_.theme.light = !settings_.theme.light;
            ApplyTheme();
            PersistSettings();
            RenderFrame();
            Log::Info(std::string("theme is now ") + (settings_.theme.light ? "light" : "dark"));
            break;

        case kTrayAdhanSound:
            settings_.adhan.sound = !settings_.adhan.sound;
            ApplyReminderSettings();
            PersistSettings();
            Log::Info(std::string("adhan sound is now ") + (settings_.adhan.sound ? "on" : "off"));
            break;

        case kTraySilentMode:
            settings_.adhan.silentMode = !settings_.adhan.silentMode;
            ApplyReminderSettings();
            PersistSettings();
            Log::Info(std::string("silent mode is now ") + (settings_.adhan.silentMode ? "on" : "off"));
            break;

        case kTrayTestAdhan:
            PlayTestAdhan();
            break;

        case kTrayExit:
            Log::Info("exit requested from the tray");
            DestroyWindow(window_);
            break;

        default:
            if (command >= kTraySkinBase &&
                command < kTraySkinBase + static_cast<int>(ui::AllSkins().size())) {
                settings_.theme.skin = ui::AllSkins()[static_cast<std::size_t>(command - kTraySkinBase)].key;
                ApplyTheme();
                PersistSettings();
                RenderFrame();
                Log::Info("theme skin is now " + settings_.theme.skin);
                break;
            }
            if (command >= kTrayAccentBase &&
                command < kTrayAccentBase + static_cast<int>(ui::AllAccents().size())) {
                settings_.theme.accentHue =
                    ui::AllAccents()[static_cast<std::size_t>(command - kTrayAccentBase)].hue;
                ApplyTheme();
                PersistSettings();
                RenderFrame();
                Log::Info("theme accent hue is now " + std::to_string(settings_.theme.accentHue));
                break;
            }
            break;
    }
}

void App::ToggleVisibility() {
    if (IsWindowVisible(window_) != FALSE) {
        StopPreview();
        ShowWindow(window_, SW_HIDE);
        Log::Info("island hidden from the tray");
        return;
    }

    ShowWindow(window_, SW_SHOWNOACTIVATE);
    RenderFrame();
    Log::Info("island shown from the tray");
}

void App::OpenSettingsFile() {
    // The tray can still open a malformed file for repair when saving is disabled.
    const auto path = configPath_.empty() ? config::DefaultConfigPath() : configPath_;
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
        if (configPath_.empty() || error) {
            Log::Warning("there is no settings file to open");
            return;
        }
        PersistSettings();
    }

    const HINSTANCE result =
        ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        Log::Warning("the settings file could not be opened (code " +
                     std::to_string(reinterpret_cast<INT_PTR>(result)) + ")");
    }
}

void App::SetStartWithWindows(bool enabled) {
    std::string error;
    if (!platform::SetStartWithWindowsEnabled(enabled, &error)) {
        Log::Error("start with Windows could not be changed: " + error);
        return;
    }

    settings_.startup.startWithWindows = enabled;
    PersistSettings();
    Log::Info(std::string("start with Windows is now ") + (enabled ? "on" : "off"));
}

void App::OnClockTick() {
    RefreshPrayerTimes();
    CheckReminders();
    // A prayer may become due between two ticks in the same clock minute.
    // Update the countdown with the reminder, including after a clock change.
    clockText_ = CurrentClockText();
    if (!settingsOpen_ && IsWindowVisible(window_)) {
        RenderFrame();
    }
}

std::wstring App::CurrentClockText() const {
    SYSTEMTIME now{};
    GetLocalTime(&now);

    wchar_t buffer[16] = {};
    if (std::swprintf(buffer, std::size(buffer), L"%02u:%02u", static_cast<unsigned>(now.wHour),
                      static_cast<unsigned>(now.wMinute)) < 0) {
        return {};
    }
    return buffer;
}

void App::OnMediaChanged() {
    if (!mediaController_) {
        return;
    }
    if (mediaController_->Refresh() && !settingsOpen_ && progress_.Value() > 0.0f) {
        RenderFrame();
    }
}

void App::StartMediaTimer() {
    if (mediaTimer_ == 0 && window_ != nullptr) {
        mediaTimer_ = SetTimer(window_, kMediaTimerId, kMediaIntervalMs, nullptr);
    }
}

void App::StopMediaTimer() {
    if (mediaTimer_ != 0 && window_ != nullptr) {
        KillTimer(window_, kMediaTimerId);
        mediaTimer_ = 0;
    }
}

bool App::HandlePanelClick() {
    if (!mediaController_ || window_ == nullptr) {
        return false;
    }

    // Controls only exist once the panel is open; while it is still growing a
    // click is a click on the island.
    const float progress = progress_.Value();
    if (progress < 0.99f) {
        return false;
    }

    POINT cursor{};
    RECT windowRect{};
    if (GetCursorPos(&cursor) == FALSE || GetWindowRect(window_, &windowRect) == FALSE) {
        return false;
    }

    // The hit test works in the same DIP space the layout and the renderer use.
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const ui::Point point{static_cast<float>(cursor.x - windowRect.left) / scale,
                          static_cast<float>(cursor.y - windowRect.top) / scale};

    const ui::IslandLayout island = ui::ComputeIslandLayout(metrics_, progress);
    const ui::MediaView view = ui::BuildMediaView(*mediaController_);
    const ui::PanelLayout layout = ui::ComputePanelLayout(island, view);
    const ui::PanelHit hit = ui::HitTestPanel(layout, point);

    switch (hit.target) {
        case ui::PanelTarget::Demos:
            settingsModel_.SetTab(ui::Tab::Demos);
            OpenSettings();
            return true;
        case ui::PanelTarget::Settings:
            OpenSettings();
            return true;
        case ui::PanelTarget::PlayPause:
            mediaController_->TogglePlayback();
            break;
        case ui::PanelTarget::Next:
            mediaController_->Next();
            break;
        case ui::PanelTarget::Previous:
            mediaController_->Previous();
            break;
        case ui::PanelTarget::Seek:
            mediaController_->SeekFraction(hit.seekFraction);
            break;
        case ui::PanelTarget::Chip: {
            if (hit.chipIndex < view.chips.size()) {
                mediaController_->SelectSession(view.chips[hit.chipIndex].id);
            }
            break;
        }
        case ui::PanelTarget::MoreSessions:
            mediaController_->SelectSession(view.nextHiddenId);
            break;
        case ui::PanelTarget::SkinSwatch: {
            const std::vector<ui::Skin>& skins = ui::AllSkins();
            if (hit.chipIndex < skins.size()) {
                settings_.theme.skin = skins[hit.chipIndex].key;
                ApplyTheme();
                PersistSettings();
                Log::Info("theme skin is now " + settings_.theme.skin);
            }
            break;
        }
        case ui::PanelTarget::LightToggle:
            settings_.theme.light = !settings_.theme.light;
            ApplyTheme();
            PersistSettings();
            Log::Info(std::string("theme is now ") + (settings_.theme.light ? "light" : "dark"));
            break;
        case ui::PanelTarget::AccentSwatch: {
            const std::vector<ui::AccentChoice>& accents = ui::AllAccents();
            if (hit.chipIndex < accents.size()) {
                settings_.theme.accentHue = accents[hit.chipIndex].hue;
                ApplyTheme();
                PersistSettings();
                Log::Info("theme accent hue is now " +
                          std::to_string(settings_.theme.accentHue));
            }
            break;
        }
        case ui::PanelTarget::None:
            return false;
    }

    // The app's own answer arrives as an event; this redraws at once so a press
    // never feels unanswered.
    RenderFrame();
    return true;
}

double App::LocalHours() const {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    return static_cast<double>(now.wHour) + static_cast<double>(now.wMinute) / 60.0 +
           static_cast<double>(now.wSecond) / 3600.0;
}

void App::RefreshPrayerTimes() {
    SYSTEMTIME now{};
    GetLocalTime(&now);

    // The offset comes from Windows, daylight saving included, so the schedule
    // follows the clock the user actually has.
    TIME_ZONE_INFORMATION zone{};
    const DWORD zoneState = GetTimeZoneInformation(&zone);
    double offsetHours = -static_cast<double>(zone.Bias) / 60.0;
    if (zoneState == TIME_ZONE_ID_DAYLIGHT) {
        offsetHours -= static_cast<double>(zone.DaylightBias) / 60.0;
    } else if (zoneState == TIME_ZONE_ID_STANDARD) {
        offsetHours -= static_cast<double>(zone.StandardBias) / 60.0;
    }

    const prayer::Settings calculation{
        {settings_.prayer.latitude, settings_.prayer.longitude}, offsetHours,
        &prayer::MethodForKey(settings_.prayer.method), AsrFromKey(settings_.prayer.asr),
        HighLatitudeFromKey(settings_.prayer.highLatitude)};
    // Recomputed when the date changes or the offset changes; otherwise the day's
    // times stand.
    const int dayKey = now.wYear * 10000 + static_cast<int>(now.wMonth) * 100 + static_cast<int>(now.wDay);
    if (dayKey == prayerDayKey_ && calculation == prayerSettings_) {
        return;
    }

    prayerDayKey_ = dayKey;
    prayerSettings_ = calculation;
    prayerToday_ = prayer::ComputeDay(now.wYear, now.wMonth, now.wDay, prayerSettings_);

    const std::chrono::year_month_day today{
        std::chrono::year{now.wYear}, std::chrono::month{now.wMonth}, std::chrono::day{now.wDay}};
    const std::chrono::year_month_day next{std::chrono::sys_days{today} + std::chrono::days{1}};
    prayerTomorrow_ = prayer::ComputeDay(static_cast<int>(next.year()),
        static_cast<int>(static_cast<unsigned>(next.month())),
        static_cast<int>(static_cast<unsigned>(next.day())), prayerSettings_);

    reminders_.SetDay(prayerDayKey_, prayerToday_, prayerTomorrow_, reminderSettings_);

    Log::Info("prayer times for " + std::to_string(now.wYear) + "-" +
              std::to_string(now.wMonth) + "-" + std::to_string(now.wDay) + ": fajr " +
              Narrow(prayer::FormatTime(prayerToday_.fajr)) + ", maghrib " +
              Narrow(prayer::FormatTime(prayerToday_.maghrib)) + ", offset " +
              std::to_string(offsetHours));
}

void App::ApplyReminderSettings() {
    reminderSettings_.enabled = settings_.adhan.enabled;
    reminderSettings_.sound = settings_.adhan.sound;
    reminderSettings_.silentMode = settings_.adhan.silentMode;
    reminderSettings_.perPrayer = settings_.adhan.perPrayer;
    reminderSettings_.minutesBefore = settings_.adhan.minutesBefore;
    reminderSettings_.quiet.enabled = settings_.adhan.quietHours;
    reminderSettings_.quiet.startMinutes = notify::ParseClockTime(settings_.adhan.quietStart, 23 * 60);
    reminderSettings_.quiet.endMinutes = notify::ParseClockTime(settings_.adhan.quietEnd, 6 * 60);

    // The schedule holds its own copy, so a change from the tray menu applies at
    // once rather than at the next midnight.
    reminders_.SetDay(prayerDayKey_, prayerToday_, prayerTomorrow_, reminderSettings_);
    if (playingReminder_) {
        CheckAudio();
    }
}

void App::LoadSoundFiles() {
    soundFiles_.clear();

    // The sounds folder sits next to the executable, wherever the user unzipped
    // it, so the working directory does not matter.
    wchar_t modulePath[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        Log::Warning("the executable's own path could not be read; no adhan sounds");
        return;
    }
    const auto directory = std::filesystem::path(modulePath).parent_path();
    demosFolder_ = directory / "demos";
    soundsFolder_ = (selfTest_ ? configPath_.parent_path() : directory) / "sounds";

    std::error_code error;
    if (!std::filesystem::is_directory(soundsFolder_, error)) {
        Log::Info("no sounds folder for automatic audio selection");
        return;
    }

    for (const auto& entry : std::filesystem::directory_iterator(soundsFolder_, error)) {
        if (!entry.is_regular_file(error)) {
            continue;
        }
        const std::wstring path = entry.path().wstring();
        if (notify::IsSupportedSoundFile(path)) {
            soundFiles_.push_back(path);
        }
    }

    std::sort(soundFiles_.begin(), soundFiles_.end());
    Log::Info(std::to_string(soundFiles_.size()) + " adhan sound file(s) found in " +
              soundsFolder_.string());
}

void App::PlayTestAdhan() {
    // Tray and Settings share one cancellable preview. Never interrupt a call
    // from the scheduler or leave an untracked test playing in the background.
    settingsStatus_.clear();
    if (!previewId_.empty()) {
        StopPreview();
    } else if (const auto* test = settingsModel_.Find("testSound")) {
        PreviewSound(*test);
    }
    if (!settingsOpen_ && !settingsStatus_.empty()) {
        Notify(L"Adhan", settingsStatus_);
    }
}

std::wstring App::ChosenSoundFor(prayer::Prayer prayer) const {
    const std::size_t index = static_cast<std::size_t>(static_cast<int>(prayer));
    return notify::ChooseSoundFile(soundFiles_, prayer,
                                   notify::ResolveSound(settings_.adhan.prayerSounds[index], demosFolder_),
                                   notify::ResolveSound(settings_.adhan.soundFile, demosFolder_));
}

void App::CheckReminders() {
    if (selfTest_ || !reminderSettings_.enabled) {
        return;
    }

    for (const notify::Event& event : reminders_.Take(LocalHours())) {
        AnnounceReminder(event);
    }
}

void App::AnnounceReminder(const notify::Event& event) {
    const std::wstring name = prayer::Name(event.prayer);
    const double time = event.prayerTime;

    std::wstring title = name;
    if (event.isBefore) {
        const int minutes = settings_.adhan.minutesBefore[static_cast<std::size_t>(
            static_cast<int>(event.prayer))];
        title += L" in " + std::to_wstring(minutes) + L" minutes";
    } else {
        title += L" " + prayer::FormatTime(time);
    }

    // The Arabic name is the one a user reads at a glance; the English name stays
    // in the title so the notification is unambiguous.
    const std::wstring text = prayer::ArabicName(event.prayer);

    Notify(title, text);
    Log::Info("adhan reminder: " + Narrow(title) + (event.silent ? " (silent)" : "") +
              (event.minutesLate > 0 ? " late by " + std::to_string(event.minutesLate) + " min" : ""));

    if (event.silent || settings_.adhan.volume <= 0) {
        return;
    }

    if (!previewId_.empty()) {
        StopPreview();
        RenderFrame();
    }
    LoadSoundFiles();
    const std::wstring file = ChosenSoundFor(event.prayer);
    if (file.empty()) {
        if (!missingSoundLogged_) {
            missingSoundLogged_ = true;
            Log::Warning("no adhan sound file matches this prayer; the reminder shows without sound");
        }
        return;
    }

    const float volume = static_cast<float>(std::clamp(settings_.adhan.volume, 0, 100)) / 100.0f;
    if (adhan_.Play(file, volume)) {
        playingReminder_ = event.prayer;
        SetTimer(window_, kAudioTimerId, 250, nullptr);
    } else {
        Log::Warning("the adhan could not be played: " + adhan_.LastError());
    }
}

void App::OnResume() {
    // Timers do not run while the machine sleeps, so the day and the reminders are
    // re-checked the moment it wakes.
    Log::Info("the machine resumed; re-checking the day");
    CheckAudio();
    OnClockTick();
}

void App::PumpFor(int milliseconds) {
    const DWORD end = GetTickCount() + static_cast<DWORD>(milliseconds);
    MSG message{};
    while (GetTickCount() < end) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(5);
    }
}

bool App::SelfTestDrag(const RECT& before) {
    const int centerX = (before.left + before.right) / 2;
    const int centerY = (before.top + before.bottom) / 2;

    if (SetCursorPos(centerX, centerY) == FALSE) {
        Log::Warning("self-test: the pointer cannot be moved; there is no interactive desktop");
        return false;
    }

    POINT cursor{};
    GetCursorPos(&cursor);
    if (cursor.x != centerX || cursor.y != centerY) {
        Log::Warning("self-test: the pointer did not move; the desktop is not interactive");
        return false;
    }

    INPUT press{};
    press.type = INPUT_MOUSE;
    press.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    SendInput(1, &press, sizeof(INPUT));
    PumpFor(80);

    for (int step = 0; step < 12; ++step) {
        INPUT move{};
        move.type = INPUT_MOUSE;
        move.mi.dx = 5;
        move.mi.dy = 0;
        move.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &move, sizeof(INPUT));
        PumpFor(30);
    }

    INPUT release{};
    release.type = INPUT_MOUSE;
    release.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(1, &release, sizeof(INPUT));
    PumpFor(150);
    return true;
}

bool App::SelfTestClick(float dipX, float dipY) {
    RECT windowRect{};
    if (GetWindowRect(window_, &windowRect) == FALSE) {
        return false;
    }

    const float scale = static_cast<float>(dpi_) / 96.0f;
    const int x = windowRect.left + static_cast<int>(std::lround(dipX * scale));
    const int y = windowRect.top + static_cast<int>(std::lround(dipY * scale));

    if (SetCursorPos(x, y) == FALSE) {
        return false;
    }
    PumpFor(40);

    INPUT inputs[2]{};
    inputs[0].type = INPUT_MOUSE;
    inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    inputs[1].type = INPUT_MOUSE;
    inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, inputs, sizeof(INPUT));
    PumpFor(120);
    return true;
}

bool App::SelfTestPressCtrlComma() {
    INPUT inputs[4]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_CONTROL;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = VK_OEM_COMMA;
    inputs[2].type = INPUT_KEYBOARD;
    inputs[2].ki.wVk = VK_OEM_COMMA;
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].type = INPUT_KEYBOARD;
    inputs[3].ki.wVk = VK_CONTROL;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;

    const bool sent = SendInput(4, inputs, sizeof(INPUT)) == 4;
    PumpFor(200);
    return sent;
}

bool App::SelfTestSoundFile() {
    const auto folder = configPath_.parent_path() / "sounds";
    std::error_code error;
    std::filesystem::create_directories(folder, error);

    // A tenth of a second of silence, written as a real wav: enough to prove the
    // folder is read and the file is accepted, without needing audio hardware.
    const std::filesystem::path file = folder / "self-test.wav";
    constexpr int kRate = 8000;
    constexpr int kSamples = kRate / 10;
    std::vector<unsigned char> bytes;
    const auto push16 = [&bytes](unsigned int value) {
        bytes.push_back(static_cast<unsigned char>(value & 0xFF));
        bytes.push_back(static_cast<unsigned char>((value >> 8) & 0xFF));
    };
    const auto push32 = [&bytes, &push16](unsigned int value) {
        push16(value & 0xFFFF);
        push16((value >> 16) & 0xFFFF);
    };
    for (const char character : std::string("RIFF")) {
        bytes.push_back(static_cast<unsigned char>(character));
    }
    push32(36u + static_cast<unsigned int>(kSamples) * 2u);
    for (const char character : std::string("WAVEfmt ")) {
        bytes.push_back(static_cast<unsigned char>(character));
    }
    push32(16u);
    push16(1u);           // PCM
    push16(1u);           // one channel
    push32(kRate);
    push32(kRate * 2u);   // byte rate
    push16(2u);           // block align
    push16(16u);          // bits per sample
    for (const char character : std::string("data")) {
        bytes.push_back(static_cast<unsigned char>(character));
    }
    push32(static_cast<unsigned int>(kSamples) * 2u);
    for (int sample = 0; sample < kSamples; ++sample) {
        push16(0);  // silence
    }

    std::ofstream out(file, std::ios::binary);
    if (!out) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    out.close();

    LoadSoundFiles();
    return out.good() && ChosenSoundFor(prayer::Prayer::Fajr) == file.wstring();
}

bool App::SaveScreenTo(const std::filesystem::path& file) {
    RECT rect{};
    if (window_ == nullptr || GetWindowRect(window_, &rect) == FALSE) {
        return false;
    }

    // A margin of desktop around the widget, so the picture shows it sitting on
    // the screen rather than floating on nothing.
    const int margin = 28;
    const int left = rect.left - margin;
    const int top = rect.top - margin;
    const int width = (rect.right - rect.left) + margin * 2;
    const int height = (rect.bottom - rect.top) + margin * 2;
    if (width <= 0 || height <= 0) {
        return false;
    }

    HDC screen = GetDC(nullptr);
    if (screen == nullptr) {
        return false;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // top down, the way a picture is read
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC memory = CreateCompatibleDC(screen);
    bool copied = false;
    if (bitmap != nullptr && bits != nullptr && memory != nullptr) {
        HGDIOBJ previous = SelectObject(memory, bitmap);
        copied = BitBlt(memory, 0, 0, width, height, screen, left, top, SRCCOPY) != FALSE;
        SelectObject(memory, previous);
    }
    if (memory != nullptr) {
        DeleteDC(memory);
    }
    ReleaseDC(nullptr, screen);

    bool written = false;
    if (copied) {
        Com<IWICImagingFactory> imaging;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_IWICImagingFactory,
                                       reinterpret_cast<void**>(imaging.Put())))) {
            Com<IWICBitmap> image;
            const UINT stride = static_cast<UINT>(width) * 4u;
            if (SUCCEEDED(imaging->CreateBitmapFromMemory(
                    static_cast<UINT>(width), static_cast<UINT>(height),
                    GUID_WICPixelFormat32bppBGRA, stride,
                    stride * static_cast<UINT>(height), static_cast<BYTE*>(bits),
                    image.Put()))) {
                written = EncodePngFile(imaging.Get(), image.Get(), file.wstring());
            }
        }
    }
    if (bitmap != nullptr) {
        DeleteObject(bitmap);
    }
    return written;
}

int App::RunScreens(const std::filesystem::path& folder) {
    Log::Info("screens: starting");
    std::error_code error;
    std::filesystem::create_directories(folder, error);

    RECT before{};
    if (window_ == nullptr || GetWindowRect(window_, &before) == FALSE) {
        Log::Error("screens: there is no window");
        return 2;
    }

    // The window grows and shrinks with an animation, so a picture taken too
    // early shows a card whose bottom is still on its way. Wait until the frame
    // has stopped changing before copying it.
    const auto settle = [this]() {
        RECT last{};
        if (GetWindowRect(window_, &last) == FALSE) {
            PumpFor(600);
            return;
        }
        for (int attempt = 0; attempt < 40; ++attempt) {
            PumpFor(100);
            RECT now{};
            if (GetWindowRect(window_, &now) == FALSE) {
                return;
            }
            if (now.left == last.left && now.top == last.top && now.right == last.right &&
                now.bottom == last.bottom) {
                return;
            }
            last = now;
        }
    };

    // Hovering the pill opens the card, the same way a person opens it.
    SetForegroundWindow(window_);
    SetCursorPos((before.left + before.right) / 2,
                 before.top + static_cast<int>((metrics_.shadowPadding + 18.0f) * dpi_ / 96.0f));
    PumpFor(900);
    settle();

    const auto panel = ui::ComputePanelLayout(BuildFrame().layout, {});
    if (!SaveScreenTo(folder / L"1-card-with-settings-button.png")) {
        Log::Error("screens: the card could not be captured");
        return 3;
    }
    Log::Info("screens: captured the open card");

    if (!SelfTestClick(panel.settingsButton.CenterX(), panel.settingsButton.CenterY()) ||
        !settingsOpen_) {
        Log::Error("screens: the Settings button did not open settings");
        return 4;
    }
    PumpFor(300);
    settle();
    if (!SaveScreenTo(folder / L"2-settings-open.png")) {
        Log::Error("screens: the settings screen could not be captured");
        return 5;
    }
    Log::Info("screens: captured the settings screen");

    ShowSettingsTab(ui::Tab::Demos);
    PumpFor(300);
    settle();
    if (!SaveScreenTo(folder / L"3-demos-page.png")) {
        Log::Error("screens: the Demos page could not be captured");
        return 6;
    }
    Log::Info("screens: captured the Demos page");

    return 0;
}

int App::RunSelfTest() {
    Log::Info("self-test: starting");

    RECT before{};
    if (window_ == nullptr || GetWindowRect(window_, &before) == FALSE) {
        Log::Error("self-test: there is no window");
        return 2;
    }
    Log::Info("self-test: window " + std::to_string(before.left) + "," + std::to_string(before.top) +
              " " + std::to_string(before.right - before.left) + "x" +
              std::to_string(before.bottom - before.top) + ", visible " +
              (IsWindowVisible(window_) != FALSE ? "yes" : "no"));
    if (IsWindowVisible(window_) == FALSE) {
        Log::Error("self-test: the window is not visible");
        return 2;
    }

    // 1. Dragging with real input.
    if (!SelfTestDrag(before)) {
        return 8;  // no interactive desktop: not a failure of the widget
    }
    RECT after{};
    GetWindowRect(window_, &after);
    const int movedX = after.left - before.left;
    Log::Info("self-test: the window moved " + std::to_string(movedX) + " px");
    if (movedX <= 0) {
        Log::Error("self-test: dragging did not move the window");
        return 3;
    }

    // 2. The tray icon.
    if (!tray_.IsAdded()) {
        Log::Error("self-test: the tray icon was not added");
        return 4;
    }
    const HICON icon = static_cast<HICON>(tray_.IconHandle());
    ICONINFO iconInfo{};
    if (icon == nullptr || GetIconInfo(icon, &iconInfo) == FALSE) {
        Log::Error("self-test: the tray icon has no image");
        return 5;
    }

    BITMAP bitmap{};
    if (GetObjectW(iconInfo.hbmColor, sizeof(bitmap), &bitmap) == 0 || bitmap.bmWidth <= 0) {
        if (iconInfo.hbmColor != nullptr) {
            DeleteObject(iconInfo.hbmColor);
        }
        if (iconInfo.hbmMask != nullptr) {
            DeleteObject(iconInfo.hbmMask);
        }
        Log::Error("self-test: the tray icon's colour bitmap cannot be read");
        return 5;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = bitmap.bmWidth;
    info.bmiHeader.biHeight = -bitmap.bmHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(bitmap.bmWidth) *
                                      static_cast<std::size_t>(bitmap.bmHeight));
    HDC screen = GetDC(nullptr);
    const int rows = GetDIBits(screen, iconInfo.hbmColor, 0, static_cast<UINT>(bitmap.bmHeight),
                               pixels.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(nullptr, screen);

    if (iconInfo.hbmColor != nullptr) {
        DeleteObject(iconInfo.hbmColor);
    }
    if (iconInfo.hbmMask != nullptr) {
        DeleteObject(iconInfo.hbmMask);
    }
    if (rows == 0) {
        Log::Error("self-test: the tray icon's pixels cannot be read");
        return 5;
    }

    std::size_t visible = 0;
    std::set<std::uint32_t> colours;
    for (const std::uint32_t pixel : pixels) {
        const std::uint32_t alpha = (pixel >> 24) & 0xFFu;
        if (alpha > 8) {
            ++visible;
            colours.insert(pixel & 0x00FFFFFFu);
        }
    }
    Log::Info("self-test: tray icon " + std::to_string(bitmap.bmWidth) + "px, " +
              std::to_string(visible) + " visible pixels, " + std::to_string(colours.size()) +
              " colours");
    if (visible == 0) {
        Log::Error("self-test: the tray icon is fully transparent");
        return 5;
    }
    if (colours.size() < 2) {
        Log::Error("self-test: the tray icon is one flat colour");
        return 5;
    }

    // 3. The menu the right click opens.
    HMENU menu = BuildMenu();
    if (menu == nullptr) {
        Log::Error("self-test: the menu could not be built");
        return 6;
    }
    const int items = GetMenuItemCount(menu);
    DestroyMenu(menu);
    Log::Info("self-test: the menu has " + std::to_string(items) + " items");
    if (items < 4) {
        Log::Error("self-test: the menu is empty");
        return 6;
    }

    // 4. The theme reaches the pixels.
    unsigned long darkPixel = 0;
    if (!surface_.ReadPixel(surface_.Width() / 2, surface_.Height() / 2, &darkPixel)) {
        Log::Error("self-test: the drawn frame cannot be read back");
        return 7;
    }

    settings_.theme.light = !settings_.theme.light;
    ApplyTheme();
    RenderFrame();
    unsigned long lightPixel = 0;
    if (!surface_.ReadPixel(surface_.Width() / 2, surface_.Height() / 2, &lightPixel)) {
        Log::Error("self-test: the drawn frame cannot be read back");
        return 7;
    }
    Log::Info("self-test: surface pixel " + Hex(darkPixel) + " became " + Hex(lightPixel));
    settings_.theme.light = !settings_.theme.light;
    ApplyTheme();
    RenderFrame();
    if (darkPixel == lightPixel) {
        Log::Error("self-test: changing the theme did not change the drawing");
        return 7;
    }

    // 5. A real left click must reach Settings. No shortcut or direct call
    // can mask a missing or unclickable panel button.
    SetForegroundWindow(window_);
    GetWindowRect(window_, &after);
    SetCursorPos((after.left + after.right) / 2,
                 after.top + static_cast<int>((metrics_.shadowPadding + 18.0f) * dpi_ / 96.0f));
    PumpFor(500);
    const auto panel = ui::ComputePanelLayout(BuildFrame().layout, {});
    if (progress_.Value() < 0.99f ||
        !SelfTestClick(panel.settingsButton.CenterX(), panel.settingsButton.CenterY()) ||
        !settingsOpen_) {
        Log::Error("self-test: the Settings button did not open settings");
        return 9;
    }
    Log::Info("self-test: the on-screen Settings button opened settings");
    RECT openRect{};
    GetWindowRect(window_, &openRect);
    Log::Info("self-test: the settings screen is " +
              std::to_string(openRect.right - openRect.left) + "x" +
              std::to_string(openRect.bottom - openRect.top));
    if (openRect.bottom - openRect.top <= before.bottom - before.top) {
        Log::Error("self-test: the settings screen did not open");
        return 9;
    }

    // The second row must change its own value, even while the first has focus.
    const auto look = BuildSettingsFrame().settingsLayout;
    const auto surface = look.controls.at(1);
    const bool light = settings_.theme.light;
    const std::string skin = settings_.theme.skin;
    if (!SelfTestClick(surface.CenterX(), surface.CenterY()) || settings_.theme.light == light ||
        settings_.theme.skin != skin) {
        Log::Error("self-test: the light surface switch changed the wrong row");
        return 10;
    }
    settingsModel_.FocusFirst();
    const std::string skinBefore = settingsModel_.Find("skin")->value;
    if (!settingsModel_.Adjust(1)) {
        Log::Error("self-test: the first settings row did not change");
        return 10;
    }
    ApplySettingsChange();
    PumpFor(120);

    const config::LoadOutcome reloaded = config::Load(configPath_);
    Log::Info("self-test: surface " + skinBefore + " became " + reloaded.settings.theme.skin);
    if (reloaded.settings.theme.skin == skinBefore) {
        Log::Error("self-test: the change did not reach the settings file");
        return 11;
    }

    // 6. Every page, clicked the way a person would click it.
    const auto beforeTabs = std::filesystem::last_write_time(configPath_);
    for (int page = 0; page < static_cast<int>(ui::kTabCount); ++page) {
        const ui::Frame frame = BuildSettingsFrame();
        if (page >= static_cast<int>(frame.settingsLayout.tabs.size())) {
            Log::Error("self-test: the settings screen has no tab " + std::to_string(page));
            return 12;
        }
        const ui::Rect& tab = frame.settingsLayout.tabs[static_cast<std::size_t>(page)];
        if (!SelfTestClick(tab.CenterX(), tab.CenterY())) {
            Log::Error("self-test: the tab could not be clicked");
            return 12;
        }
        if (static_cast<int>(settingsModel_.CurrentTab()) != page) {
            Log::Error("self-test: clicking tab " + std::to_string(page) + " did not open it");
            return 12;
        }
    }
    if (std::filesystem::last_write_time(configPath_) != beforeTabs) {
        Log::Error("self-test: navigation rewrote the config");
        return 12;
    }
    Log::Info("self-test: clicked all settings tabs without rewriting the config");

    ShowSettingsTab(ui::Tab::Demos);
    const auto demos = BuildSettingsFrame().settingsLayout;
    const auto use = demos.controls.at(1);
    if (!SelfTestClick(use.CenterX(), use.CenterY()) ||
        config::Load(configPath_).settings.adhan.soundFile != notify::kDemoSounds.front().key ||
        ChosenSoundFor(prayer::Prayer::Isha).empty()) {
        Log::Error("self-test: demo assignment did not persist or resolve");
        return 17;
    }
    ShowSettingsTab(ui::Tab::Sound);
    const auto reset = BuildSettingsFrame().settingsLayout.secondary.at(0);
    if (!SelfTestClick(reset.CenterX(), reset.CenterY()) ||
        !config::Load(configPath_).settings.adhan.soundFile.empty()) {
        Log::Error("self-test: returning to Auto failed");
        return 17;
    }
    Log::Info("self-test: selected a demo and returned to automatic sound");

    // 7. A change on the adhan page reaches the file too.
    settingsModel_.SetTab(ui::Tab::Adhan);
    const bool volumeBefore = settingsModel_.Find("volume") != nullptr;
    if (!volumeBefore) {
        Log::Error("self-test: the adhan page has no volume row");
        return 13;
    }
    while (settingsModel_.Find("volume") != nullptr &&
           settingsModel_.Rows()[static_cast<std::size_t>(settingsModel_.Focus())].id != "volume") {
        if (!settingsModel_.MoveFocus(1)) {
            break;
        }
    }
    const std::string volumeText = settingsModel_.Find("volume")->value;
    // Down rather than up: the volume starts at its maximum, where going up
    // changes nothing and would look like a failure of the saving.
    settingsModel_.Adjust(-1);
    ApplySettingsChange();
    PumpFor(120);
    const config::LoadOutcome afterVolume = config::Load(configPath_);
    Log::Info("self-test: volume " + volumeText + " became " +
              std::to_string(afterVolume.settings.adhan.volume));
    if (std::to_string(afterVolume.settings.adhan.volume) == volumeText) {
        Log::Error("self-test: the adhan change did not reach the settings file");
        return 13;
    }

    // 8. The adhan folder: a wav in sounds is found and can be played.
    if (!SelfTestSoundFile()) {
        Log::Error("self-test: a wav in the sounds folder was not found");
        return 14;
    }
    HandleTrayCommand(kTrayTestAdhan);
    if (previewId_ != "testSound") {
        Log::Error("self-test: the tray did not start a cancellable preview");
        return 14;
    }
    HandleTrayCommand(kTrayTestAdhan);
    if (!previewId_.empty() || adhan_.IsPlaying()) {
        Log::Error("self-test: the tray did not stop the preview");
        return 14;
    }
    Log::Info("self-test: the tray started and stopped an audio preview");
    PlayTestAdhan();
    PumpFor(200);
    StopPreview();
    std::error_code cleanupError;
    std::filesystem::remove(soundsFolder_ / "self-test.wav", cleanupError);
    Log::Info("self-test: found the WAV fixture and requested playback");
    if (!adhan_.LastError().empty()) {
        Log::Warning("self-test: audio output unavailable: " + adhan_.LastError());
    }

    // 9. The place picker: its row opens the map, a click on the map moves the
    //    place, and the new coordinates reach the settings file.
    {
        settingsModel_.SetTab(ui::Tab::Prayer);
        while (settingsModel_.Rows()[static_cast<std::size_t>(settingsModel_.Focus())].id !=
               "pickOnMap") {
            if (!settingsModel_.MoveFocus(1)) {
                break;
            }
        }

        const ui::Frame prayer = BuildSettingsFrame();
        const auto position =
            std::find(prayer.settingsLayout.rowIndices.begin(),
                      prayer.settingsLayout.rowIndices.end(), settingsModel_.Focus());
        if (position == prayer.settingsLayout.rowIndices.end()) {
            Log::Error("self-test: the prayer page has no map row");
            return 16;
        }
        const std::size_t row =
            static_cast<std::size_t>(position - prayer.settingsLayout.rowIndices.begin());
        const ui::Rect button = prayer.settingsLayout.controls[row];
        if (!SelfTestClick(button.CenterX(), button.CenterY()) || !settingsMap_) {
            Log::Error("self-test: the place picker did not open");
            return 16;
        }

        // A quarter of the way across the map and a quarter down: a place that is
        // certainly not the one it started on.
        const ui::Frame mapFrame = BuildSettingsFrame();
        const ui::MapLayout mapLayout = ui::ComputeMapLayout(mapFrame.layout.shape);
        const float x = mapLayout.area.left + mapLayout.area.Width() * 0.25f;
        const float y = mapLayout.area.top + mapLayout.area.Height() * 0.25f;
        if (!SelfTestClick(x, y)) {
            Log::Error("self-test: the click on the map could not be sent");
            return 16;
        }

        const config::LoadOutcome afterMap = config::Load(configPath_);
        const double lat = afterMap.settings.prayer.latitude;
        const double lon = afterMap.settings.prayer.longitude;
        Log::Info("self-test: the map set the place to " + std::to_string(lat) + ", " +
                  std::to_string(lon));
        if (lat != prayerSettings_.coordinates.latitude ||
            lon != prayerSettings_.coordinates.longitude) {
            Log::Error("self-test: map changed the file but not the live calculation");
            return 16;
        }
        if (lat == config::Defaults().prayer.latitude &&
            lon == config::Defaults().prayer.longitude) {
            Log::Error("self-test: the place did not change");
            return 16;
        }

        const ui::Frame done = BuildSettingsFrame();
        const ui::MapLayout doneLayout = ui::ComputeMapLayout(done.layout.shape);
        if (!SelfTestClick(doneLayout.back.CenterX(), doneLayout.back.CenterY()) || settingsMap_) {
            Log::Error("self-test: the map did not close");
            return 16;
        }
        Log::Info("self-test: the place picker opened, took a click, and closed");
    }

    // The notification identity is reported rather than enforced: a machine with
    // notifications switched off answers no, and the tray balloon is the
    // documented fallback for exactly that case. When the system will take one,
    // the toast is shown and then looked for in the notification history, which
    // is where Windows files what it actually put on the screen.
    if (notify::ToastAvailable()) {
        const std::wstring body = L"Self test";
        const bool shown = notify::ShowToast(L"Dynamic Island", body);
        bool filed = false;
        for (int attempt = 0; attempt < 20 && !filed; ++attempt) {
            filed = notify::ToastInHistory(body);
            if (!filed) {
                PumpFor(100);
            }
        }
        Log::Info(std::string("self-test: notifications are ") + notify::ToastSettingName() +
                  "; the toast was shown: " + (shown ? "yes" : "no") +
                  ", and Windows filed it: " + (filed ? "yes" : "no"));
    } else {
        Log::Info(std::string("self-test: notifications are ") + notify::ToastSettingName() +
                  "; reminders use the tray balloon");
    }

    // 9. Close with the cross, then open it again from the menu.
    const ui::Frame closing = BuildSettingsFrame();
    if (!SelfTestClick(closing.settingsLayout.close.CenterX(),
                       closing.settingsLayout.close.CenterY())) {
        Log::Error("self-test: the close button could not be clicked");
        return 15;
    }
    PumpFor(200);
    RECT closedRect{};
    GetWindowRect(window_, &closedRect);
    Log::Info("self-test: after the cross the window is " +
              std::to_string(closedRect.right - closedRect.left) + "x" +
              std::to_string(closedRect.bottom - closedRect.top));
    // The panel behind the screen is taller than a short settings page, so the
    // height alone does not tell them apart; what matters is that the screen is
    // gone and the island is drawn again.
    if (settingsOpen_) {
        Log::Error("self-test: the settings screen did not close");
        return 15;
    }
    SelfTestPressCtrlComma();
    if (settingsOpen_) {
        CloseSettings();
    } else {
        Log::Warning("self-test: the desktop did not deliver Ctrl+comma");
    }
    HandleTrayCommand(kTraySettings);
    PumpFor(200);
    if (!settingsOpen_) {
        Log::Error("self-test: the settings screen did not reopen from the menu");
        return 16;
    }
    CloseSettings();
    PumpFor(150);
    Log::Info("self-test: everything held");
    return 0;
}

void App::PersistSettings() {
    if (configPath_.empty()) {
        settingsStatus_ = L"Changes are temporary";
        return;
    }

    // Every change is written as it happens: the settings screen has no OK
    // button, so the file has to keep up with the screen.
    std::string error;
    if (config::Save(settings_, configPath_, &error)) {
        Log::Info("settings saved to " + configPath_.string());
    } else {
        settingsStatus_ = L"Could not save changes";
        Log::Error("could not save settings: " + error);
    }
}

}  // namespace di
