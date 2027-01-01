#pragma once

#include <windows.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "config/Settings.h"
#include "media/MediaController.h"
#include "notify/Reminders.h"
#include "platform/Audio.h"
#include "media/MediaSource.h"
#include "platform/MediaSessionsWinRt.h"
#include "platform/Monitors.h"
#include "prayer/PrayerSchedule.h"
#include "prayer/Adhkar.h"
#include "prayer/PrayerTimes.h"
#include "platform/Tray.h"
#include "ui/Animation.h"
#include "ui/Layout.h"
#include "ui/MediaView.h"
#include "ui/PanelLayout.h"
#include "ui/SettingsModel.h"
#include "ui/SettingsView.h"
#include "ui/Renderer.h"
#include "ui/Surface.h"

namespace di {

// Owns the island window, its animation and the message loop.
//
// The window is a layered popup with per-pixel alpha: the renderer draws the shape
// into a bitmap, UpdateLayeredWindow hands it to the desktop compositor, and the
// window is sized to the shape so transparent pixels never swallow a click meant
// for the desktop behind it.
class App {
public:
    static constexpr wchar_t kWindowClass[] = L"DynamicIsland.Window";
    static constexpr wchar_t kWindowTitle[] = L"Dynamic Island";

    // The desktop self-test uses a temporary settings file and skips autostart.
    App(config::Settings settings, std::filesystem::path configPath, bool selfTest = false);
    ~App();

    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // Creates the window, the renderer and the tray icon, and shows the island.
    bool Create();

    // Runs the message loop until the island exits. Returns the process exit code.
    int Run();

    // Drives the island on a real desktop and reports what actually happened:
    // the window, a drag with real input, the tray icon's pixels, the menu and
    // the theme reaching the screen. Returns 0 when everything held, and a
    // distinct code per failure so CI says which one broke.
    int RunSelfTest();

    // Drains the message queue for a while, so posted input is actually handled
    // while the self test waits.
    void PumpFor(int milliseconds);
    // Moves the real pointer and presses the real button over the island.
    bool SelfTestDrag(const RECT& before);
    // Clicks a point given in the island's own DIP space, with real input.
    bool SelfTestClick(float dipX, float dipY);
    // Presses Ctrl and comma, the shortcut that opens the settings screen.
    bool SelfTestPressCtrlComma();
    // Writes a short wav into the sounds folder so the adhan has something to
    // load, then checks it was found.
    bool SelfTestSoundFile();

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    bool InitializeGraphics();
    bool CreateIslandWindow();

    // Draws the current animation frame and blits it to the window.
    void RenderFrame();

    void UpdateExpansionState(bool newHover = false);
    void StartAnimationTimer();
    void OnAnimationTick();

    void OnMouseEnter();
    void OnMouseLeave();
    void OnLeftButtonDown();
    void OnLeftButtonUp();
    void DragToCursor();
    void EndDrag();

    // Rebuilds the theme from the settings and the system accent.
    void ApplyTheme();
    void OnDpiChanged(unsigned int dpi);
    void OnDisplayChanged();
    void ResolveMonitorForStartup();
    void ResolveMonitorForWindow();
    void ApplySavedPlacement();
    void SavePlacementFromWindow();
    void ClampPlacementToMonitor();

    void AddTrayIcon();
    void ShowTrayMenu();
    // Builds the island's menu. Separated from showing it so the self test can
    // check what it contains without opening a modal popup.
    HMENU BuildMenu();
    void HandleTrayCommand(int command);
    void ToggleVisibility();
    void OpenSettingsFile();
    void SetStartWithWindows(bool enabled);

    void OnClockTick();
    void ArmClock();
    std::wstring CurrentClockText() const;

    // Recomputes the day's prayer times when the date, the place or the clock's
    // offset changes. Cheap enough to run on every clock tick.
    void RefreshPrayerTimes();
    void UpdatePrayerView();
    double LocalHours() const;

    // The adhan: what is due now, how to say it, and what to play.
    void ApplyReminderSettings();
    void CheckReminders();
    void AnnounceReminder(const notify::Event& event);
    void LoadSoundFiles();
    void PlayTestAdhan();
    // The place picker: the settings screen's map, and the place it is centred on.
    void OpenMap();
    void CloseMap();

    // Says something to the user: a Windows toast when the system will take one,
    // the tray balloon otherwise. The choice is made once, not per reminder.
    void Notify(const std::wstring& title, const std::wstring& text);
    // Claims the notification identity for this process, so a toast can be
    // attributed to the program rather than to a nameless window.
    void RegisterNotificationIdentity();

    // The file the adhan should play for a prayer: the one chosen for it, the one
    // chosen for every prayer, or the sounds folder's own rule.
    std::wstring ChosenSoundFor(prayer::Prayer prayer) const;
    void OnResume();

    // Media sessions. Windows reports changes on its own threads; the notifier
    // posts a message and the panel re-reads the sessions here, on the thread
    // that owns the window.
    void OnMediaChanged();
    bool HandlePanelClick();

    // The settings screen: the same window, showing the rows instead of the
    // pill. Every change is applied and saved at once; there is no OK button.
    static constexpr UINT_PTR kAudioTimerId = 4;
    void StopPreview();
    void CheckAudio();
    void PreviewSound(const ui::Row& row);
    void ActivateSetting(const ui::Row& row);
    void ShowSettingsTab(ui::Tab tab);
    void ScrollSettings(float delta);
    float SettingsHeight() const;
    void OpenSettings();
    void CloseSettings();
    bool HandleSettingsClick(float x, float y);
    bool HandleSettingsKey(unsigned int key);
    void ApplySettingsChange();
    void ShowMedia();
    void HideMedia();
    void UpdateMediaTimer();

    void UpdatePanelSize();
    void SetShortcut(bool enabled, bool restoring = false);
    void ShowTool(ui::Tool page);
    void CloseTool();
    void ChangeWeek(int offset);
    void FilterCities();
    void ToolAction(ui::Target target);
    bool ToolKey(unsigned int key);
    void HomeAction(ui::Target target);
    void OpenAt(ui::Tab tab, const std::string& row = {});
    void StopReminder();
    void SetTemporaryMute(bool muted);
    void FillDailyView(ui::DailyView& view, double hours) const;
    ui::Frame BuildFrame() const;
    ui::Frame BuildSettingsFrame() const;
    // The window's size in DIPs, which depends on which screen is showing.
    float ScreenDipWidth() const;
    float ScreenDipHeight() const;
    void PersistSettings();

    static double NowSeconds();

    config::Settings settings_;
    std::filesystem::path configPath_;
    bool savePending_ = false;

    HWND window_ = nullptr;

    ui::Renderer renderer_;
    ui::LayeredSurface surface_;
    ui::Theme theme_;
    ui::Metrics metrics_;

    platform::TrayIcon tray_;
    std::vector<platform::MonitorInfo> monitors_;
    int monitorIndex_ = -1;
    ui::Placement placement_;
    unsigned int dpi_ = 96;
    unsigned int contentDpi_ = 96;

    platform::WinRtMediaSource mediaSource_;
    std::unique_ptr<media::MediaController> mediaController_;
    media::ChangeNotifier mediaNotifier_;
    bool mediaVisible_ = false;
    UINT_PTR mediaTimer_ = 0;

    ui::Progress progress_;
    bool hovered_ = false;
    bool pinned_ = false;
    bool trackingLeave_ = false;

    bool dragging_ = false;
    bool dragMoved_ = false;
    int dragMoveCount_ = 0;
    POINT dragStart_{};
    POINT dragOrigin_{};
    POINT dragWindowOrigin_{};

    UINT_PTR animationTimer_ = 0;
    UINT_PTR clockTimer_ = 0;
    std::wstring clockText_;

    prayer::Settings prayerSettings_;
    ui::PrayerView prayerView_;
    std::optional<prayer::FastingInterval> fasting_;
    prayer::Day prayerYesterday_{};
    prayer::Day prayerToday_{};
    prayer::Day prayerTomorrow_{};
    prayer::Day prayerDayAfterTomorrow_{};
    int prayerDayKey_ = -1;
    prayer::Date today_{};
    prayer::Corrections corrections_{};
    prayer::ZoneOffset zoneOffset_;
    ui::ToolView tool_;
    std::vector<ui::ToolView> toolHistory_;
    ui::Target homeHover_;
    prayer::Adhkar adhkar_;
    bool returnToSettings_ = false;
    bool shortcutActive_ = false;
    ULONGLONG muteUntil_ = 0;
    static constexpr UINT_PTR kMuteTimerId = 5;

    notify::Schedule reminders_;
    notify::Settings reminderSettings_;
    platform::AdhanPlayer adhan_;
    std::filesystem::path soundsFolder_;
    std::filesystem::path demosFolder_;
    std::string previewId_;
    unsigned previewSeconds_ = 0;
    std::optional<prayer::Prayer> playingReminder_;
    std::wstring settingsStatus_;
    std::vector<std::wstring> soundFiles_;
    bool missingSoundLogged_ = false;
    bool toastChecked_ = false;
    bool toastUsable_ = false;

    bool presentFailed_ = false;
    bool selfTest_ = false;

    // The settings screen's own state. The model is built from the settings and
    // edited in place, so what is on screen is what is about to be saved.
    ui::SettingsModel settingsModel_{settings_};
    bool settingsOpen_ = false;
    // The map the place picker shows while it is open, over the settings screen.
    bool settingsMap_ = false;
    ui::MapView mapView_{};
    float settingsScroll_ = 0.0f;
    bool settingsHot_ = false;
    int settingsHover_ = -1;    // the row under the pointer
    int settingsPressed_ = -1;  // the row the button went down on
};

}  // namespace di
