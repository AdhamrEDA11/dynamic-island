#include "app/App.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "app/Log.h"
#include "platform/FileDialog.h"

namespace di {

void App::UpdatePanelSize() {
    // Both mouse and keyboard selection can change the visible timeline
    // without generating a system media event.
    UpdateMediaTimer();
    const auto preferred = ui::MetricsFromSettings(settings_);
    const bool adhkar = settings_.prayer.adhkar != "off";
    if (settings_.window.classicPanel) {
        metrics_.expandedHeight = std::max(preferred.expandedHeight,
            ui::panel::kRequiredHeight + (adhkar ? ui::kDhikrHeight : 0));
        return;
    }
    const float height = ui::HomeHeight(mediaController_ && mediaController_->HasSessions(),
        mediaController_ && mediaController_->CanSeek(),
        mediaController_ && mediaController_->SessionCount() > 1, settings_.prayer.fastingCountdown,
        adhkar);
    metrics_.expandedHeight = std::max(height, preferred.expandedHeight > 344
        ? preferred.expandedHeight : metrics_.collapsedHeight);
}

void App::SetShortcut(bool enabled, bool restoring) {
    if (selfTest_ || shortcutActive_ == enabled) return;
    if (enabled) {
        shortcutActive_ = RegisterHotKey(window_, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'I') != FALSE;
        if (!shortcutActive_) {
            // A temporary conflict at login must not erase the user's
            // preference when an unrelated setting is saved later.
            if (!restoring) {
                settings_.window.globalShortcut = false;
                settingsModel_.Refresh(settings_);
            }
            settingsStatus_ = L"Shortcut unavailable";
            Log::Warning("Ctrl+Alt+I is already in use or could not be registered");
        }
    } else {
        UnregisterHotKey(window_, 1);
        shortcutActive_ = false;
    }
}

void App::FillDailyView(ui::DailyView& view, double hours) const {
    view.pinned = pinned_;
    view.sky = ui::SkyFor(prayerToday_, hours);
    view.place = ui::PlaceName(prayerSettings_.coordinates);
    view.date = prayer::DateLabel(today_);
    view.showFast = settings_.prayer.fastingCountdown;
    view.fast = fasting_;
    view.hover = homeHover_;
    if (view.hover.action == ui::Action::Prayer && view.hover.index >= 0 &&
        view.hover.index < prayer::kPrayerCount) {
        const auto i = static_cast<std::size_t>(view.hover.index);
        const int early = settings_.adhan.minutesBefore[i];
        const bool active = settings_.adhan.enabled && settings_.adhan.perPrayer[i];
        view.date = prayer::Name(static_cast<prayer::Prayer>(i));
        view.date += active ? L"  ·  Alert on" : L"  ·  Alert off";
        if (active && early) view.date += L"  +  " + std::to_wstring(early) + L" min early";
    } else if (view.hover.action == ui::Action::Palette) {
        view.date = L"Change theme and accent";
    }
    const auto now = GetTickCount64();
    if (view.calling) view.audio = L"Stop adhan";
    else if (!previewId_.empty()) view.audio = L"Stop demo";
    else if (muteUntil_ > now) {
        view.muted = true;
        view.audio = L"Muted " + std::to_wstring((muteUntil_ - now + 59999) / 60000) + L"m";
    } else if (!settings_.adhan.enabled) view.audio = L"Alerts off";
    else if (settings_.adhan.silentMode) view.audio = L"Silent";
    else if (!settings_.adhan.sound || settings_.adhan.volume == 0) view.audio = L"Audio off";
    else if (reminderSettings_.quiet.Contains(static_cast<int>(hours * 60 + 1e-9)))
        view.audio = L"Quiet hours";
    else view.audio = L"Mute 1 hr";
}

void App::StopReminder() {
    if (!playingReminder_) return;
    KillTimer(window_, kAudioTimerId);
    adhan_.Stop();
    playingReminder_.reset();
    RenderFrame();
}

void App::SetTemporaryMute(bool muted) {
    constexpr UINT duration = 60 * 60 * 1000;
    KillTimer(window_, kMuteTimerId);
    muteUntil_ = muted ? GetTickCount64() + duration : 0;
    if (muted) SetTimer(window_, kMuteTimerId, duration, nullptr);
    ApplyReminderSettings();
    RenderFrame();
}

void App::OpenAt(ui::Tab tab, const std::string& row) {
    toolHistory_.clear();
    tool_ = {};
    settingsMap_ = false;
    settingsModel_.SetTab(tab);
    OpenSettings();
    if (!row.empty()) {
        const auto& rows = settingsModel_.Rows();
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].id == row && settingsModel_.FocusRow(static_cast<int>(i))) {
                settingsScroll_ = ui::RevealRow(settingsScroll_, BuildSettingsFrame().settingsLayout,
                                                settingsModel_.Focus());
                break;
            }
        }
    }
    RenderFrame();
}

void App::HomeAction(ui::Target target) {
    using enum ui::Action;
    switch (target.action) {
        case Location: ShowTool(ui::Tool::Cities); break;
        case Week: ShowTool(ui::Tool::Week); break;
        case Qibla: ShowTool(ui::Tool::Qibla); break;
        case Settings: OpenSettings(); break;
        case Demos: OpenAt(ui::Tab::Demos); break;
        case Palette: OpenAt(ui::Tab::Appearance); break;
        case Prayer:
            OpenAt(ui::Tab::Adhan, settings_.adhan.enabled
                   ? "prayer" + std::to_string(target.index) : "adhanEnabled");
            break;
        case Pin:
            pinned_ = !pinned_;
            UpdateExpansionState();
            RenderFrame();
            break;
        case Quiet:
            if (playingReminder_) StopReminder();
            else if (!previewId_.empty()) {
                StopPreview();
                RenderFrame();
            } else if (muteUntil_) SetTemporaryMute(false);
            else if (!settings_.adhan.enabled) OpenAt(ui::Tab::Adhan, "adhanEnabled");
            else if (settings_.adhan.silentMode) OpenAt(ui::Tab::Adhan, "silentMode");
            else if (!settings_.adhan.sound) OpenAt(ui::Tab::Adhan, "playSound");
            else if (!settings_.adhan.volume) OpenAt(ui::Tab::Adhan, "volume");
            else if (reminderSettings_.quiet.Contains(static_cast<int>(LocalHours() * 60 + 1e-9)))
                OpenAt(ui::Tab::Adhan, "quietHours");
            else SetTemporaryMute(true);
            break;
        default: break;
    }
}

void App::ChangeWeek(int offset) {
    tool_.weekOffset = std::clamp(offset, -52, 52);
    tool_.week = prayer::PlanWeek(today_ + std::chrono::days{tool_.weekOffset * 7},
                                   prayerSettings_, corrections_, zoneOffset_);
    tool_.method = prayerSettings_.method->name;
    tool_.status.clear();
}

void App::FilterCities() {
    tool_.cities = prayer::FindCities(tool_.query, settings_.prayer.recentCities);
    tool_.selected = tool_.scroll = 0;
}

void App::ShowTool(ui::Tool page) {
    if (tool_.page == ui::Tool::None) {
        returnToSettings_ = settingsOpen_;
        toolHistory_.clear();
    } else {
        toolHistory_.push_back(std::move(tool_));
    }
    StopPreview();
    tool_ = {};
    tool_.page = page;
    tool_.place = prayerSettings_.coordinates;
    if (page == ui::Tool::Cities) FilterCities();
    if (page == ui::Tool::Week) ChangeWeek(0);
    if (!settingsOpen_) OpenSettings();
    else RenderFrame();
}

void App::CloseTool() {
    settingsHover_ = settingsPressed_ = -1;
    if (!toolHistory_.empty()) {
        tool_ = std::move(toolHistory_.back());
        toolHistory_.pop_back();
        tool_.place = prayerSettings_.coordinates;
        RenderFrame();
        return;
    }
    tool_ = {};
    if (returnToSettings_) RenderFrame();
    else CloseSettings();
}

void App::ToolAction(ui::Target target) {
    using enum ui::Action;
    const auto layout = ui::ToolPositions(BuildSettingsFrame().layout.shape, tool_.page);
    switch (target.action) {
        case Back: CloseTool(); return;
        case Location: ShowTool(ui::Tool::Cities); return;
        case Week: ShowTool(ui::Tool::Week); return;
        case Earlier: ChangeWeek(tool_.weekOffset - 1); break;
        case Today: ChangeWeek(0); break;
        case Later: ChangeWeek(tool_.weekOffset + 1); break;
        case Copy:
            tool_.status = platform::CopyText(window_,
                prayer::WeekText(tool_.week, ui::PlaceName(tool_.place)))
                ? L"Week copied to clipboard" : L"Clipboard unavailable. Try again.";
            break;
        case Export: {
            const auto text = prayer::Calendar(tool_.week, std::chrono::floor<std::chrono::seconds>(
                                              std::chrono::system_clock::now()));
            const auto result = platform::SaveCalendar(window_, text);
            tool_.status = result == platform::SaveResult::Saved ? L"Calendar saved" :
                result == platform::SaveResult::Cancelled ? L"" : L"Could not save this calendar";
            break;
        }
        case Clear: tool_.query.clear(); FilterCities(); break;
        case Up:
        case Down:
            ui::MoveCity(tool_, target.action == Up ? -layout.count : layout.count, layout.count);
            break;
        case Map:
            toolHistory_.push_back(std::move(tool_));
            tool_ = {};
            OpenMap();
            return;
        case City: {
            if (target.index < 0 || target.index >= static_cast<int>(tool_.cities.size())) return;
            const auto& city = *tool_.cities[static_cast<std::size_t>(target.index)];
            auto changed = settings_;
            changed.prayer.latitude = city.point.latitude;
            changed.prayer.longitude = city.point.longitude;
            prayer::RememberCity(changed.prayer.recentCities, city);
            settingsModel_.Refresh(changed);
            settingsStatus_ = city.Name() + L" · PC time";
            ApplySettingsChange();
            CloseTool();
            return;
        }
        default: return;
    }
    RenderFrame();
}

bool App::ToolKey(unsigned int key) {
    using enum ui::Action;
    if (key == VK_ESCAPE) {
        CloseTool();
        return true;
    }
    if (tool_.page == ui::Tool::Cities) {
        const int rows = ui::ToolPositions(BuildSettingsFrame().layout.shape, tool_.page).count;
        switch (key) {
            case 'V':
                if (GetKeyState(VK_CONTROL) >= 0) return false;
                tool_.query += platform::PasteLine(window_, ui::ToolView::kMaxQuery - tool_.query.size());
                FilterCities();
                break;
            case VK_RETURN: ToolAction({City, tool_.selected}); return true;
            case VK_BACK:
                if (!tool_.query.empty()) tool_.query.pop_back();
                FilterCities();
                break;
            case VK_DELETE: ToolAction({Clear}); return true;
            case VK_UP: ui::MoveCity(tool_, -1, rows); break;
            case VK_DOWN: ui::MoveCity(tool_, 1, rows); break;
            case VK_PRIOR: ToolAction({Up}); return true;
            case VK_NEXT: ToolAction({Down}); return true;
            case VK_HOME: ui::MoveCity(tool_, -static_cast<int>(tool_.cities.size()), rows); break;
            case VK_END: ui::MoveCity(tool_, static_cast<int>(tool_.cities.size()), rows); break;
            default: return false;
        }
        RenderFrame();
    } else if (tool_.page == ui::Tool::Week) {
        if (key == VK_LEFT || key == VK_PRIOR) ToolAction({Earlier});
        else if (key == VK_RIGHT || key == VK_NEXT) ToolAction({Later});
        else if (key == VK_HOME) ToolAction({Today});
        else if (key == 'C' && GetKeyState(VK_CONTROL) < 0) ToolAction({Copy});
        else if (key == 'S' && GetKeyState(VK_CONTROL) < 0) ToolAction({Export});
        else return false;
    } else return false;
    return true;
}

}  // namespace di
