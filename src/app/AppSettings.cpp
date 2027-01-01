#include "app/App.h"

#include <algorithm>

#include "app/Log.h"
#include "notify/DemoSounds.h"
#include "notify/SoundFiles.h"
#include "platform/Autostart.h"
#include "platform/FileDialog.h"

namespace di {

float App::SettingsHeight() const {
    if (settingsMap_) {
        return ui::map::kTotalHeight;
    }
    const bool tool = tool_.page != ui::Tool::None;
    const float desired = tool ? 414.0f : ui::SettingsHeightFor(settingsModel_);
    if (monitorIndex_ < 0 || monitorIndex_ >= static_cast<int>(monitors_.size())) {
        return desired;
    }
    const auto& monitor = monitors_[static_cast<std::size_t>(monitorIndex_)];
    return ui::SettingsViewportHeight(desired, tool ? 310.0f : 200.0f, metrics_.shadowPadding,
                                      dpi_, monitor.WorkHeight());
}

void App::OpenSettings() {
    if (IsWindowVisible(window_) == FALSE) {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
    }
    if (!settingsOpen_) {
        settingsModel_.Refresh(settings_);
        settingsModel_.FocusFirst();
        settingsScroll_ = 0.0f;
        settingsOpen_ = true;
        settingsHot_ = false;
        homeHover_ = {};
        settingsHover_ = settingsPressed_ = -1;
        settingsStatus_.clear();
        HideMedia();
        progress_ = ui::Progress(1.0f);
        RenderFrame();
    }
    SetForegroundWindow(window_);
}

void App::CloseSettings() {
    if (!settingsOpen_) {
        return;
    }
    StopPreview();
    settingsMap_ = false;
    tool_ = {};
    toolHistory_.clear();
    UpdatePanelSize();
    settingsOpen_ = false;
    settingsScroll_ = 0.0f;
    UpdateExpansionState();
    RenderFrame();
}

void App::ShowSettingsTab(ui::Tab tab) {
    if (settingsModel_.SetTab(tab)) {
        StopPreview();
        settingsStatus_.clear();
        settingsHover_ = settingsPressed_ = -1;
        settingsScroll_ = 0.0f;
        RenderFrame();
    }
}

void App::ScrollSettings(float delta) {
    const auto frame = BuildSettingsFrame();
    const auto& layout = frame.settingsLayout;
    const float offset = ui::ClampScroll(settingsScroll_, layout);
    settingsScroll_ = ui::ClampScroll(offset + delta, layout);
    if (settingsScroll_ != offset) {
        settingsHover_ = settingsPressed_ = -1;
        ui::FocusAfterScroll(settingsModel_,
            ui::ComputeSettingsLayout(settingsModel_, frame.layout.shape, settingsScroll_));
        RenderFrame();
    }
}

void App::OpenMap() {
    mapView_ = ui::ViewFor(settings_.prayer.latitude, settings_.prayer.longitude,
                           ui::map::kMaxSpanLon);
    settingsMap_ = true;
    RenderFrame();
}

void App::CloseMap() {
    settingsMap_ = false;
    if (!toolHistory_.empty()) {
        // A map selection completes the location picker. Otherwise return
        // to the same query, scroll position and keyboard selection.
        if (toolHistory_.back().place != prayerSettings_.coordinates) toolHistory_.pop_back();
        CloseTool();
        return;
    }
    RenderFrame();
}

// Only touch the subsystems affected by an edit. Focus, scrolling and previews
// must never write the file, change autostart or rebuild the schedule.
void App::ApplySettingsChange() {
    const auto& next = settingsModel_.Settings();
    if (settings_ != next) {
        const auto before = settings_;
        settings_ = next;
        if (before.theme != settings_.theme) {
            ApplyTheme();
        }
        if (before.prayer != settings_.prayer) {
            RefreshPrayerTimes();
            if (before.prayer.adhkar != settings_.prayer.adhkar) {
                adhkar_ = {};
                UpdatePanelSize();
            }
            if (before.prayer.fastingCountdown != settings_.prayer.fastingCountdown) {
                UpdatePrayerView();
                UpdatePanelSize();
            }
        }
        if (before.adhan != settings_.adhan) {
            ApplyReminderSettings();
            if (settings_.adhan.volume == 0) StopPreview();
            adhan_.SetVolume(static_cast<float>(settings_.adhan.volume) / 100.0f);
        }
        if (before.window.globalShortcut != settings_.window.globalShortcut) {
            SetShortcut(settings_.window.globalShortcut);
        }
        if (before.window.classicPanel != settings_.window.classicPanel) {
            UpdatePanelSize();
        }
        if (before.window.position != settings_.window.position) {
            ApplySavedPlacement();
        }
        if (before.window.alwaysOnTop != settings_.window.alwaysOnTop) {
            SetWindowPos(window_, settings_.window.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
                         0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        if (!selfTest_ && before.startup != settings_.startup) {
            std::string error;
            if (!platform::SetStartWithWindowsEnabled(settings_.startup.startWithWindows, &error)) {
                Log::Error(error);
                settings_.startup = before.startup;
                settingsModel_.Refresh(settings_);
                settingsStatus_ = L"Could not change startup";
            }
        }
        PersistSettings();
    }
    RenderFrame();
}

void App::ActivateSetting(const ui::Row& row) {
    if (row.kind == ui::RowKind::Choice || row.kind == ui::RowKind::Toggle) {
        settingsModel_.Adjust(1);
    } else if (row.kind == ui::RowKind::Prayer) {
        settingsModel_.TogglePrayer(settingsModel_.Focus());
    } else if (row.kind == ui::RowKind::Demo) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(notify::ResolveSound(row.id, demosFolder_), error)) {
            settingsStatus_ = L"Demo file is missing";
        } else if (settingsModel_.UseDemo(row.id)) {
            settingsStatus_ = L"Assigned to " + settingsModel_.Find("demoTarget")->display;
        }
    } else if (row.soundSlot >= -1) {
        StopPreview();
        const auto path = platform::PickSoundFile(window_);
        if (!path.empty()) {
            auto changed = settings_;
            auto& slot = row.soundSlot < 0 ? changed.adhan.soundFile
                : changed.adhan.prayerSounds[static_cast<std::size_t>(row.soundSlot)];
            slot = notify::ToUtf8(path);
            settingsModel_.Refresh(changed);
        }
    } else if (row.id == "testSound") {
        PreviewSound(row);
    } else if (row.id == "resetPosition") {
        auto changed = settings_;
        changed.window.position = {};
        settingsModel_.Refresh(changed);
    } else if (row.id == "cities") {
        ShowTool(ui::Tool::Cities);
    } else if (row.id == "week") {
        ShowTool(ui::Tool::Week);
    } else if (row.id == "qibla") {
        ShowTool(ui::Tool::Qibla);
    } else if (row.id == "shortcuts") {
        ShowTool(ui::Tool::Shortcuts);
    } else if (row.id == "clearCities") {
        auto changed = settings_;
        changed.prayer.recentCities = {};
        settingsModel_.Refresh(changed);
        settingsStatus_ = L"Recent cities cleared";
    } else if (row.id == "resetOffsets") {
        auto changed = settings_;
        changed.prayer.corrections = {};
        settingsModel_.Refresh(changed);
        settingsStatus_ = L"Time adjustments cleared";
    } else if (row.id == "pickOnMap") {
        OpenMap();
    }
}

bool App::HandleSettingsClick(float x, float y) {
    const ui::Frame frame = BuildSettingsFrame();
    if (tool_.page != ui::Tool::None) {
        ToolAction(ui::ToolHit(ui::ToolPositions(frame.layout.shape, tool_.page), tool_, {x, y}));
        return true;
    }
    if (settingsMap_) {
        const auto layout = ui::ComputeMapLayout(frame.layout.shape);
        const auto hit = ui::HitTestMap(layout, mapView_, {x, y});
        if (hit.close) {
            CloseSettings();
        } else if (hit.back) {
            CloseMap();
        } else if (hit.zoomIn || hit.zoomOut) {
            // The world overview is centred on (0, 0). Zoom back into the
            // selected location even after visiting that overview.
            const auto selection = ui::ViewFor(settings_.prayer.latitude,
                                                settings_.prayer.longitude, mapView_.spanLon);
            mapView_ = ui::Zoomed(selection, hit.zoomIn ? 1 : -1);
            RenderFrame();
        } else if (hit.onMap) {
            auto changed = settings_;
            changed.prayer.latitude = hit.lat;
            changed.prayer.longitude = hit.lon;
            mapView_ = ui::ViewFor(hit.lat, hit.lon, mapView_.spanLon);
            settingsModel_.Refresh(changed);
            ApplySettingsChange();
        }
        return true;
    }
    const auto step = ui::StepForClick(settingsModel_, frame.settingsLayout, {x, y});
    if (step.close) {
        CloseSettings();
        return true;
    }
    if (step.tab >= 0) {
        ShowSettingsTab(static_cast<ui::Tab>(step.tab));
        return true;
    }
    if (!step.handled || !settingsModel_.FocusRow(step.focus)) {
        return false;
    }
    settingsPressed_ = step.focus;
    settingsStatus_.clear();
    const auto& row = settingsModel_.Rows()[static_cast<std::size_t>(step.focus)];
    if (step.preview) {
        PreviewSound(row);
    } else if (step.activate) {
        ActivateSetting(row);
    } else if (step.togglePrayer) {
        settingsModel_.TogglePrayer(step.focus);
    } else if (step.reset || step.adjust != 0) {
        if (step.reset) {
            StopPreview();
        }
        settingsModel_.Adjust(step.reset ? -1 : step.adjust);
    } else if (step.hue >= 0.0f) {
        settingsModel_.SetAccentFraction(step.hue);
    }
    ApplySettingsChange();
    return true;
}

bool App::HandleSettingsKey(unsigned int key) {
    if (tool_.page != ui::Tool::None) return ToolKey(key);
    if (settingsMap_) {
        if (key == VK_ESCAPE) {
            CloseMap();
            return true;
        }
        return false;
    }
    if (key == VK_TAB) {
        const int direction = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
        const int current = static_cast<int>(settingsModel_.CurrentTab());
        ShowSettingsTab(static_cast<ui::Tab>((current + direction + ui::kTabCount) % ui::kTabCount));
        return true;
    }
    ui::SettingsKey translated = ui::SettingsKey::Unknown;
    switch (key) {
        case VK_UP: translated = ui::SettingsKey::Up; break;
        case VK_DOWN: translated = ui::SettingsKey::Down; break;
        case VK_LEFT: translated = ui::SettingsKey::Left; break;
        case VK_RIGHT: translated = ui::SettingsKey::Right; break;
        case VK_PRIOR: translated = ui::SettingsKey::PageUp; break;
        case VK_NEXT: translated = ui::SettingsKey::PageDown; break;
        case VK_HOME: translated = ui::SettingsKey::Home; break;
        case VK_END: translated = ui::SettingsKey::End; break;
        case VK_RETURN:
        case VK_SPACE: translated = ui::SettingsKey::Activate; break;
        case VK_ESCAPE: translated = ui::SettingsKey::Close; break;
        case 'P': translated = ui::SettingsKey::Activate; break;
        default: return false;
    }
    const auto step = ui::StepForKey(translated);
    if (step.close) {
        CloseSettings();
        return true;
    }
    if (step.scrollBy != 0.0f) {
        ScrollSettings(step.scrollBy);
        return true;
    }
    if (step.activate || step.adjust != 0) {
        // A resize or a viewport full of disabled rows can hide focus.
        // The first press brings it into view without editing it.
        const auto layout = BuildSettingsFrame().settingsLayout;
        const float reveal = ui::RevealRow(settingsScroll_, layout, settingsModel_.Focus());
        if (reveal != ui::ClampScroll(settingsScroll_, layout)) {
            settingsScroll_ = reveal;
            RenderFrame();
            return true;
        }
    }
    settingsStatus_.clear();
    if (step.moveFocus != 0) {
        settingsModel_.MoveFocus(step.moveFocus);
    }
    if (settingsModel_.Focus() >= 0) {
        const auto& row = settingsModel_.Rows()[static_cast<std::size_t>(settingsModel_.Focus())];
        if (step.adjust != 0) {
            if (row.soundSlot >= -1 && step.adjust < 0) {
                StopPreview();
            }
            settingsModel_.Adjust(step.adjust);
        } else if (step.activate) {
            if (key == 'P' || (key == VK_SPACE && row.kind == ui::RowKind::Demo)) {
                PreviewSound(row);
            } else {
                ActivateSetting(row);
            }
        }
    }
    if (!settingsMap_ && tool_.page == ui::Tool::None) {
        settingsScroll_ = ui::RevealRow(settingsScroll_, BuildSettingsFrame().settingsLayout,
                                        settingsModel_.Focus());
    }
    ApplySettingsChange();
    return true;
}

void App::StopPreview() {
    if (!previewId_.empty()) {
        KillTimer(window_, kAudioTimerId);
        adhan_.Stop();
        previewId_.clear();
        previewSeconds_ = 0;
    }
}

void App::PreviewSound(const ui::Row& row) {
    if (row.kind != ui::RowKind::Demo && row.soundSlot < -1 && row.id != "testSound") {
        return;
    }
    const bool stop = previewId_ == row.id;
    StopPreview();
    if (stop) {
        return;
    }
    if (adhan_.IsPlaying()) {
        settingsStatus_ = L"Reminder playing";
        return;
    }
    if (playingReminder_) {
        CheckAudio();
    }
    if (settings_.adhan.volume <= 0) {
        settingsStatus_ = L"Turn up adhan volume";
        return;
    }
    std::wstring path;
    if (row.kind == ui::RowKind::Demo) {
        path = notify::ResolveSound(row.id, demosFolder_);
    } else {
        LoadSoundFiles();
        if (row.soundSlot == -1) {
            path = notify::ChooseSharedSound(soundFiles_,
                notify::ResolveSound(settings_.adhan.soundFile, demosFolder_), demosFolder_);
        } else {
            path = ChosenSoundFor(static_cast<prayer::Prayer>(std::max(0, row.soundSlot)));
        }
    }
    if (path.empty() || !adhan_.Play(path, static_cast<float>(settings_.adhan.volume) / 100.0f)) {
        settingsStatus_ = row.kind == ui::RowKind::Demo
            ? L"Demo file is missing" : L"Missing audio · Restore demos";
        return;
    }
    previewId_ = row.id;
    SetTimer(window_, kAudioTimerId, 250, nullptr);
}

void App::CheckAudio() {
    if (playingReminder_) {
        // Quiet hours can start during a long call. Explicit previews are
        // independent from scheduled audio, including when silent mode is on.
        if (!adhan_.IsPlaying() || settings_.adhan.volume <= 0 ||
            !reminderSettings_.AllowsAudio(*playingReminder_, LocalHours())) {
            StopReminder();
        }
        return;
    }
    if (previewId_.empty()) return;
    if (!adhan_.IsPlaying()) {
        StopPreview();
        if (!adhan_.LastError().empty()) {
            settingsStatus_ = L"Check audio file or device";
            if (!settingsOpen_ && !selfTest_) {
                Notify(L"Adhan", settingsStatus_);
            }
        }
        RenderFrame();
    } else if (settingsOpen_ && notify::FindDemo(previewId_)) {
        const auto elapsed = adhan_.ElapsedSeconds();
        if (elapsed != previewSeconds_) {
            previewSeconds_ = elapsed;
            RenderFrame();
        }
    }
}

}  // namespace di
