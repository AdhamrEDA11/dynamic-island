#pragma once

#include "ui/PanelLayout.h"
#include "prayer/Adhkar.h"
#include "prayer/Places.h"
#include "prayer/Planner.h"

namespace di::ui {

enum class Tool { None, Cities, Week, Qibla, Shortcuts };
enum class Sky { Dawn, Day, Sunset, Night };
enum class Action {
    None, Location, Quiet, Settings, Week, Prayer, Qibla, Demos, Pin, Palette,
    Back, Earlier, Today, Later, Copy, Export, City, Map, Clear, Up, Down
};
struct Target {
    Action action = Action::None;
    int index = 0;
    bool operator==(const Target&) const = default;
};

struct DailyView {
    Sky sky = Sky::Day;
    std::wstring place;
    std::wstring date;
    std::wstring audio;
    bool showFast = false;
    std::optional<prayer::FastingInterval> fast;
    bool pinned = false;
    bool muted = false;
    std::optional<prayer::Prayer> calling;
    Target hover;
};

struct ToolView {
    static constexpr std::size_t kMaxQuery = 42;
    Tool page = Tool::None;
    std::wstring status;
    std::wstring query;
    std::vector<const prayer::City*> cities;
    int selected = 0;
    int scroll = 0;
    prayer::Coordinates place;
    prayer::Week week;
    int weekOffset = 0;
    std::wstring method;
};

struct HomeLayout {
    Rect scene, location, quiet, settings, dhikr, date, week;
    std::array<Rect, prayer::kPrayerCount> times;
    Rect fasting, qibla, demos, pin, palette;
    PanelLayout media;
};
struct ToolLayout {
    Rect back, title, subheading, previous, next, centre, primary, secondary, search, clear;
    Rect list;
    int count = 0;
    float rowHeight = 0;
    Rect Row(int i) const;
};

Sky SkyFor(const prayer::Day& day, double now);
std::wstring PlaceName(prayer::Coordinates place);
inline constexpr float kDhikrHeight = 46;
Rect DhikrArea(const IslandLayout& island, bool dashboard);
float HomeHeight(bool hasSession, bool timeline, bool multiple, bool fasting = false,
                 bool adhkar = true);
HomeLayout HomePositions(const IslandLayout& island, const MediaView& media, bool fasting = false,
                         bool adhkar = true);
Target HomeHit(const HomeLayout& layout, Point point);
ToolLayout ToolPositions(Rect window, Tool page);
Target ToolHit(const ToolLayout& layout, const ToolView& tool, Point point);
void MoveCity(ToolView& view, int delta, int pageSize);

}  // namespace di::ui
