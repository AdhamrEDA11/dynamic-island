#pragma once

#include <chrono>
#include <cstddef>
#include <string_view>

namespace di::prayer {

enum class Season { Off, Daily, Ramadan, DhulHijjah };

struct Dhikr {
    std::wstring_view text;
    Season season = Season::Off;
};

// The civil date and decimal hours use the same local clock as the dashboard.
Season AdhkarSeason(std::string_view mode, std::chrono::sys_days date,
                    double localHours, double maghrib);

// Advance only on entry. Frames, media updates and mouse motion read Current().
class Adhkar {
public:
    void Next(Season season);
    Dhikr Current() const { return current_; }

private:
    Dhikr current_{};
    std::size_t next_ = 0;
};

}  // namespace di::prayer
