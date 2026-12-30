#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "prayer/PrayerTimes.h"

namespace di::prayer {

struct City {
    const char* name;
    const wchar_t* country;
    Coordinates point;
    const wchar_t* aliases = L"";
    std::wstring Name() const;
};

using RecentPlaces = std::array<std::string, 3>;
const City* CityAt(Coordinates place);
std::vector<const City*> FindCities(const std::wstring& query, const RecentPlaces& recent = {});
void RememberCity(RecentPlaces& recent, const City& city);

struct Direction {
    double kilometres;
    std::optional<double> degrees;  // clockwise from true north
};

Direction Qibla(Coordinates place);

}  // namespace di::prayer
