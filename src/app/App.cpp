#include "app/App.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <vector>
#include <cstdio>
#include <fstream>
#include <cwchar>
#include <iterator>
#include <string>

#include "app/Log.h"
#include "notify/SoundFiles.h"
#include "notify/Toast.h"
#include "platform/Autostart.h"
#include "platform/FileDialog.h"
#include "platform/SystemTheme.h"

namespace di {
namespace {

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

// Which prayer a sound row in the settings screen stands for: -1 for the row that
// covers every prayer, 0 to 5 for one prayer, and kNoSoundRow for anything else.
constexpr int kNoSoundRow = -2;
int SoundRowPrayer(const std::string& id) {
    if (id == "adhanSound") {
        return -1;
    }
    if (id.rfind("sound", 0) != 0 || id.size() != 6 || id[5] < '0' || id[5] > '5') {
        return kNoSoundRow;
    }
    return id[5] - '0';
}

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

    PersistSettings();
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
    if (!selfTest_ && settings_.startup.startWithWindows != platform::IsStartWithWindowsEnabled()) {
        SetStartWithWindows(settings_.startup.startWithWindows);
    }

    // The place and the calculation come from the settings file, so a user who
    // wants another method edits one line and restarts.
    prayerSettings_.coordinates =
        prayer::Coordinates{settings_.prayer.latitude, settings_.prayer.longitude};
    prayerSettings_.method = &prayer::MethodForKey(settings_.prayer.method);
    prayerSettings_.asr = AsrFromKey(settings_.prayer.asr);
    prayerSettings_.highLatitude = HighLatitudeFromKey(settings_.prayer.highLatitude);

    ApplyReminderSettings();
    LoadSoundFiles();
    RefreshPrayerTimes();
    clockText_ = CurrentClockText();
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
            } else if (!hovered_) {
                OnMouseEnter();
            }
            return 0;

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
            OnLeftButtonUp();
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
    return settingsOpen_ ? ui::SettingsHeightFor(settingsModel_) + 2.0f * metrics_.shadowPadding
                         : ui::WindowDipHeight(metrics_, progress_.Value());
}

ui::Frame App::BuildSettingsFrame() const {
    ui::Frame frame;
    const float padding = metrics_.shadowPadding;
    const float height =
        settingsMap_ ? ui::map::kTotalHeight : ui::SettingsHeightFor(settingsModel_);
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
    frame.settingsFocus = settingsFocus_;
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
    frame.skinKey = settings_.theme.skin;
    frame.lightSurface = settings_.theme.light;
    frame.accentHue = settings_.theme.accentHue;
    if (!clockText_.empty()) {
        frame.clock = clockText_;
    }
    if (mediaController_) {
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
    const float progress = progress_.Value();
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

void App::OpenSettings() {
    settingsModel_.Refresh(settings_);
    settingsModel_.FocusFirst();
    settingsFocus_ = settingsModel_.Focus();
    settingsScroll_ = 0.0f;
    settingsOpen_ = true;
    settingsHover_ = -1;
    settingsPressed_ = -1;
    pinned_ = true;
    progress_.SetTarget(1.0f, NowSeconds());
    RenderFrame();
    SetForegroundWindow(window_);
    Log::Info("the settings screen opened");
}

void App::CloseSettings() {
    if (!settingsOpen_) {
        return;
    }
    settingsMap_ = false;
    settingsOpen_ = false;
    settingsScroll_ = 0.0f;
    pinned_ = false;
    UpdateExpansionState();
    RenderFrame();
    Log::Info("the settings screen closed");
}

void App::OpenMap() {
    mapView_ = ui::ViewFor(settings_.prayer.latitude, settings_.prayer.longitude,
                           ui::map::kMaxSpanLon);
    settingsMap_ = true;
    RenderFrame();
    Log::Info("the place picker opened");
}

void App::CloseMap() {
    settingsMap_ = false;
    RenderFrame();
    Log::Info("the place picker closed");
}

void App::ApplySettingsChange() {
    settings_ = settingsModel_.Settings();
    PersistSettings();
    ApplyTheme();

    if (settings_.startup.startWithWindows != platform::IsStartWithWindowsEnabled()) {
        SetStartWithWindows(settings_.startup.startWithWindows);
    }

    SetWindowPos(window_, settings_.window.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    RefreshPrayerTimes();
    ApplyReminderSettings();
    RenderFrame();
}

bool App::HandleSettingsClick(float x, float y) {
    const ui::Frame frame = BuildSettingsFrame();

    if (settingsMap_) {
        const ui::MapLayout layout = ui::ComputeMapLayout(frame.layout.shape);
        const ui::MapHit hit = ui::HitTestMap(layout, mapView_, ui::Point{x, y});
        if (hit.close) {
            CloseSettings();
            return true;
        }
        if (hit.back) {
            CloseMap();
            return true;
        }
        if (hit.zoomIn || hit.zoomOut) {
            mapView_ = ui::Zoomed(mapView_, hit.zoomIn ? 1 : -1);
            RenderFrame();
            return true;
        }
        if (hit.onMap) {
            settings_.prayer.latitude = hit.lat;
            settings_.prayer.longitude = hit.lon;
            mapView_ = ui::ViewFor(hit.lat, hit.lon, mapView_.spanLon);
            settingsModel_.Refresh(settings_);
            ApplySettingsChange();
            Log::Info("the place is now " + std::to_string(hit.lat) + ", " +
                      std::to_string(hit.lon));
            return true;
        }
        return true;  // the map is the whole screen: a click elsewhere does nothing
    }

    const ui::SettingsClickStep step =
        ui::StepForClick(settingsModel_, frame.settingsLayout, ui::Point{x, y});

    if (step.close) {
        CloseSettings();
        return true;
    }
    if (!step.handled) {
        return false;
    }

    if (step.tab >= 0) {
        settingsModel_.SetTab(static_cast<ui::Tab>(step.tab));
        settingsFocus_ = settingsModel_.Focus();
        settingsScroll_ = 0.0f;
        RenderFrame();
        return true;
    }

    if (step.focus >= 0) {
        settingsFocus_ = step.focus;
    }
    if (step.togglePrayer) {
        settingsModel_.TogglePrayer(step.focus);
    }
    if (step.reset) {
        // The Auto button beside a sound's Choose: back to the sounds folder.
        settingsModel_.Adjust(-1);
    }
    if (step.adjust != 0) {
        settingsModel_.Adjust(step.adjust);
    }
    if (step.hue >= 0.0f) {
        settingsModel_.SetAccentFraction(step.hue);
    }
    if (step.activate) {
        const ui::Row& row = settingsModel_.Rows()[static_cast<std::size_t>(step.focus)];
        if (row.id == "resetPosition") {
            settings_.window.position = config::WindowPosition{};
            PersistSettings();
            ApplySavedPlacement();
        } else if (row.id == "pickOnMap") {
            OpenMap();
        } else if (SoundRowPrayer(row.id) != kNoSoundRow) {
            ChooseAdhanSound(SoundRowPrayer(row.id));
        } else if (row.id == "testSound") {
            PlayTestAdhan();
        }
    }

    ApplySettingsChange();
    return true;
}

bool App::HandleSettingsKey(unsigned int key) {
    if (settingsMap_) {
        // The map is not a list of rows: escape closes the screen, and the rest of
        // the keyboard belongs to whatever has focus outside it.
        if (key == VK_ESCAPE) {
            CloseMap();
            return true;
        }
        return false;
    }

    ui::SettingsKey translated = ui::SettingsKey::Unknown;
    switch (key) {
        case VK_UP:
            translated = ui::SettingsKey::Up;
            break;
        case VK_DOWN:
            translated = ui::SettingsKey::Down;
            break;
        case VK_LEFT:
            translated = ui::SettingsKey::Left;
            break;
        case VK_RIGHT:
            translated = ui::SettingsKey::Right;
            break;
        case VK_PRIOR:
            translated = ui::SettingsKey::PageUp;
            break;
        case VK_NEXT:
            translated = ui::SettingsKey::PageDown;
            break;
        case VK_HOME:
            translated = ui::SettingsKey::Home;
            break;
        case VK_END:
            translated = ui::SettingsKey::End;
            break;
        case VK_RETURN:
        case VK_SPACE:
            translated = ui::SettingsKey::Activate;
            break;
        case VK_ESCAPE:
            translated = ui::SettingsKey::Close;
            break;
        default:
            return false;
    }

    const ui::SettingsStep step = ui::StepForKey(translated);
    if (!step.handled) {
        return false;
    }
    if (step.close) {
        CloseSettings();
        return true;
    }
    if (step.moveFocus != 0) {
        settingsModel_.MoveFocus(step.moveFocus);
        settingsFocus_ = settingsModel_.Focus();
    }
    if (step.adjust != 0) {
        settingsModel_.Adjust(step.adjust);
    }
    if (step.activate && settingsFocus_ >= 0) {
        const ui::Row& row = settingsModel_.Rows()[static_cast<std::size_t>(settingsFocus_)];
        if (row.kind == ui::RowKind::Toggle || row.kind == ui::RowKind::Choice) {
            settingsModel_.Adjust(1);
        } else if (row.kind == ui::RowKind::Prayer) {
            settingsModel_.TogglePrayer(settingsFocus_);
        } else if (row.id == "pickOnMap") {
            OpenMap();
        } else if (SoundRowPrayer(row.id) != kNoSoundRow) {
            ChooseAdhanSound(SoundRowPrayer(row.id));
        } else if (row.id == "testSound") {
            PlayTestAdhan();
        } else if (row.id == "resetPosition") {
            settings_.window.position = config::WindowPosition{};
            PersistSettings();
            ApplySavedPlacement();
        }
    }

    // Keep the focused row on screen.
    const ui::Frame frame = BuildSettingsFrame();
    if (settingsFocus_ >= 0 &&
        settingsFocus_ < static_cast<int>(frame.settingsLayout.rows.size())) {
        const ui::Rect& line =
            frame.settingsLayout.rows[static_cast<std::size_t>(settingsFocus_)];
        if (line.top < frame.settingsLayout.viewport.top) {
            settingsScroll_ = ui::ClampScroll(
                settingsScroll_ - (frame.settingsLayout.viewport.top - line.top) - 4.0f,
                frame.settingsLayout);
        } else if (line.bottom > frame.settingsLayout.viewport.bottom) {
            settingsScroll_ = ui::ClampScroll(
                settingsScroll_ + (line.bottom - frame.settingsLayout.viewport.bottom) + 4.0f,
                frame.settingsLayout);
        }
    }

    if (step.scrollBy != 0.0f) {
        settingsScroll_ = ui::ClampScroll(settingsScroll_ + step.scrollBy, frame.settingsLayout);
    }

    ApplySettingsChange();
    return true;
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
    AppendMenuW(menu, MF_STRING, kTrayTestAdhan, L"Test the adhan");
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
        ShowWindow(window_, SW_HIDE);
        Log::Info("island hidden from the tray");
        return;
    }

    ShowWindow(window_, SW_SHOWNOACTIVATE);
    RenderFrame();
    Log::Info("island shown from the tray");
}

void App::OpenSettingsFile() {
    if (configPath_.empty()) {
        Log::Warning("there is no settings path to open");
        return;
    }

    // Make sure the file exists before handing it to the shell, so the user opens
    // a real document rather than an error.
    if (!std::filesystem::exists(configPath_)) {
        PersistSettings();
    }

    const HINSTANCE result =
        ShellExecuteW(nullptr, L"open", configPath_.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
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
    bool redraw = mediaController_ && mediaController_->Refresh();

    const std::wstring next = CurrentClockText();
    if (!next.empty() && next != clockText_) {
        clockText_ = next;
        redraw = true;
    }

    if (redraw) {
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
    if (mediaController_->Refresh()) {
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
            const std::vector<media::SessionState>& sessions = mediaController_->Sessions();
            if (hit.chipIndex < sessions.size()) {
                mediaController_->SelectSession(sessions[hit.chipIndex].id);
            }
            break;
        }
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

    // Recomputed when the date changes or the offset changes; otherwise the day's
    // times stand.
    const int dayKey = now.wYear * 10000 + static_cast<int>(now.wMonth) * 100 + static_cast<int>(now.wDay);
    if (dayKey == prayerDayKey_ && offsetHours == prayerUtcOffsetHours_) {
        return;
    }

    prayerDayKey_ = dayKey;
    prayerUtcOffsetHours_ = offsetHours;
    prayerSettings_.utcOffsetHours = offsetHours;
    prayerToday_ = prayer::ComputeDay(now.wYear, now.wMonth, now.wDay, prayerSettings_);

    SYSTEMTIME next = now;
    next.wDay = static_cast<WORD>(next.wDay + 1);
    // SYSTEMTIME does not roll over on its own; NormalizeDate is not a thing, so
    // the day after the last of the month is the first of the next one.
    static const WORD kDaysInMonth[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const WORD daysInMonth = kDaysInMonth[next.wMonth];
    if (next.wDay > daysInMonth) {
        next.wDay = 1;
        next.wMonth = static_cast<WORD>(next.wMonth + 1);
        if (next.wMonth > 12) {
            next.wMonth = 1;
            next.wYear = static_cast<WORD>(next.wYear + 1);
        }
    }
    prayerTomorrow_ = prayer::ComputeDay(next.wYear, next.wMonth, next.wDay, prayerSettings_);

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
    soundsFolder_ = std::filesystem::path(modulePath).parent_path() / "sounds";

    std::error_code error;
    if (!std::filesystem::is_directory(soundsFolder_, error)) {
        Log::Info("no sounds folder next to the executable; the adhan will show without sound");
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

    Log::Info(std::to_string(soundFiles_.size()) + " adhan sound file(s) found in " +
              soundsFolder_.string());
}

void App::PlayTestAdhan() {
    if (soundFiles_.empty()) {
        LoadSoundFiles();
    }

    const std::wstring file = ChosenSoundFor(prayer::Prayer::Fajr);
    if (file.empty()) {
        Log::Warning("no adhan sound file to test with");
        Notify(L"Adhan", L"No sound file found in the sounds folder.");
        return;
    }

    const float volume = static_cast<float>(std::clamp(settings_.adhan.volume, 0, 100)) / 100.0f;
    if (!adhan_.Play(file, volume)) {
        Log::Warning("the test adhan could not be played: " + adhan_.LastError());
    }
}

void App::ChooseAdhanSound(int prayerIndex) {
    const std::wstring file = platform::PickSoundFile(window_);
    if (file.empty()) {
        Log::Info("the adhan sound was not changed: the dialog was closed");
        return;
    }

    const std::string chosen = notify::ToUtf8(file);
    if (prayerIndex >= 0 && prayerIndex < static_cast<int>(settings_.adhan.prayerSounds.size())) {
        settings_.adhan.prayerSounds[static_cast<std::size_t>(prayerIndex)] = chosen;
    } else {
        settings_.adhan.soundFile = chosen;
    }

    settingsModel_.Refresh(settings_);
    settingsFocus_ = settingsModel_.Focus();
    RenderFrame();
    Log::Info("the adhan sound is now " + chosen +
              (prayerIndex >= 0 ? " for prayer " + std::to_string(prayerIndex)
                                : " for every prayer"));
}

std::wstring App::ChosenSoundFor(prayer::Prayer prayer) const {
    const std::size_t index = static_cast<std::size_t>(static_cast<int>(prayer));
    return notify::ChooseSoundFile(soundFiles_, prayer,
                                   notify::FromUtf8(settings_.adhan.prayerSounds[index]),
                                   notify::FromUtf8(settings_.adhan.soundFile));
}

void App::CheckReminders() {
    if (!reminderSettings_.enabled) {
        return;
    }

    for (const notify::Event& event : reminders_.Take(LocalHours())) {
        AnnounceReminder(event);
    }
}

void App::AnnounceReminder(const notify::Event& event) {
    const std::wstring name = prayer::Name(event.prayer);
    const double time = prayer::TimeOf(prayerToday_, event.prayer);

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

    if (event.silent || !reminderSettings_.sound) {
        return;
    }

    if (soundFiles_.empty()) {
        LoadSoundFiles();
    }
    const std::wstring file = ChosenSoundFor(event.prayer);
    if (file.empty()) {
        if (!missingSoundLogged_) {
            missingSoundLogged_ = true;
            Log::Warning("no adhan sound file matches this prayer; the reminder shows without sound");
        }
        return;
    }

    const float volume = static_cast<float>(std::clamp(settings_.adhan.volume, 0, 100)) / 100.0f;
    if (!adhan_.Play(file, volume)) {
        Log::Warning("the adhan could not be played: " + adhan_.LastError());
    }
}

void App::OnResume() {
    // Timers do not run while the machine sleeps, so the day and the reminders are
    // re-checked the moment it wakes.
    Log::Info("the machine resumed; re-checking the day");
    RefreshPrayerTimes();
    CheckReminders();
    RenderFrame();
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
    wchar_t modulePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
        return false;
    }

    const std::filesystem::path folder =
        std::filesystem::path(modulePath).parent_path() / "sounds";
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
    return !soundFiles_.empty();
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

    // 5. The settings screen: it opens from the shortcut, it is bigger than the
    //    pill, a row changes, and the change reaches the file.
    SetForegroundWindow(window_);
    SelfTestPressCtrlComma();
    if (!settingsOpen_) {
        // Injected keys need the window to hold the focus; on a runner that has
        // none, the screen is opened directly and the shortcut is reported as
        // unexercised rather than failed.
        Log::Warning("self-test: Ctrl and comma did not reach the window; opening directly");
        OpenSettings();
    }
    PumpFor(200);
    if (!settingsOpen_) {
        Log::Error("self-test: the settings screen did not open");
        return 9;
    }
    RECT openRect{};
    GetWindowRect(window_, &openRect);
    Log::Info("self-test: the settings screen is " +
              std::to_string(openRect.right - openRect.left) + "x" +
              std::to_string(openRect.bottom - openRect.top));
    if (openRect.bottom - openRect.top <= before.bottom - before.top) {
        Log::Error("self-test: the settings screen did not open");
        return 9;
    }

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
    Log::Info("self-test: all four pages opened by clicking their tabs");

    // 7. A change on the adhan page reaches the file too.
    settingsModel_.SetTab(ui::Tab::Adhan);
    settingsFocus_ = settingsModel_.Focus();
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
    PlayTestAdhan();
    PumpFor(200);
    Log::Info("self-test: the adhan sound was found and played");

    // 9. The place picker: its row opens the map, a click on the map moves the
    //    place, and the new coordinates reach the settings file.
    {
        settingsModel_.SetTab(ui::Tab::Prayer);
        settingsFocus_ = settingsModel_.Focus();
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
        return;  // the self test runs without a file of its own
    }

    // Every change is written as it happens: the settings screen has no OK
    // button, so the file has to keep up with the screen.
    std::string error;
    if (config::Save(settings_, configPath_, &error)) {
        Log::Info("settings saved to " + configPath_.string());
    } else {
        Log::Error("could not save settings: " + error);
    }
}

}  // namespace di
