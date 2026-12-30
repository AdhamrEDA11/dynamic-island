#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace di::prayer {

// A place on Earth, in degrees. East and north are positive.
struct Coordinates {
    double latitude = 30.0444;
    double longitude = 31.2357;

    bool operator==(const Coordinates&) const = default;
};

// A calculation method: the twilight angles that decide Fajr and Isha, plus the
// extra minutes some authorities add after sunset.
//
// Methods are data, not code: adding one is a line in a table.
struct Method {
    const char* key;           // stable name for the settings file
    const wchar_t* name;       // what the settings list shows
    double fajrAngle;          // degrees below the horizon
    double ishaAngle;          // degrees below the horizon
    double ishaMinutes;        // when above zero, Isha is this many minutes after Maghrib
    double maghribMinutes;     // minutes added after sunset
};

// The presets the settings offer.
const Method& EgyptianGeneralAuthority();
const Method& MuslimWorldLeague();
const Method& UmmAlQura();
const Method& IslamicSocietyOfNorthAmerica();
const Method& UniversityOfIslamicSciencesKarachi();
const Method& InstituteOfGeophysicsUniversityOfTehran();
const Method& ShiaIthnaAshari();

// Every preset, in the order the settings list shows them.
const std::vector<const Method*>& AllMethods();

// Looks a method up by its key; the Egyptian method when the key is unknown, so
// a damaged settings file still produces times.
const Method& MethodForKey(const std::string& key);

// The shadow ratio that marks Asr: the standard school (shadow equal to the
// object) or the Hanafi school (twice the object).
enum class AsrSchool {
    Standard,
    Hanafi,
};

// What to do when the sun never reaches the twilight angle, which happens inside
// the Arctic and Antarctic circles for part of the year.
enum class HighLatitudeRule {
    None,             // leave the time empty
    MiddleOfTheNight, // Fajr and Isha at the middle of the night
    OneSeventh,       // a seventh of the night
    AngleBased,       // the night split in proportion to the twilight angle
};

struct Settings {
    Coordinates coordinates{};
    // Hours ahead of UTC, including daylight saving. The application takes this
    // from Windows so the schedule follows the machine's clock.
    double utcOffsetHours = 2.0;
    const Method* method = &EgyptianGeneralAuthority();
    AsrSchool asr = AsrSchool::Standard;
    HighLatitudeRule highLatitude = HighLatitudeRule::AngleBased;

    bool operator==(const Settings&) const = default;
};

// One day's times, in local decimal hours (13.25 is 13:15).
//
// A time that does not occur on that date is NaN, which the panel shows as
// "--:--" rather than inventing a number.
struct Day {
    double fajr = 0.0;
    double sunrise = 0.0;
    double dhuhr = 0.0;
    double asr = 0.0;
    double maghrib = 0.0;
    double isha = 0.0;
    // LocalDay retains the original offset at each instant. A wall time
    // alone cannot distinguish the two occurrences of a repeated hour.
    std::optional<std::array<double, 6>> offsets{};
};

// The six times for a local date.
Day ComputeDay(int year, int month, int day, const Settings& settings);

// The next prayer after `localHours`, as an index into the day, or -1 when the
// day is over. Fajr is 0 and Isha is 5.
int NextPrayerIndex(const Day& day, double localHours);

// "05:16" for 5.27 hours, and "--:--" for a time that does not occur.
std::wstring FormatTime(double localHours);

// Minutes from one decimal-hour time to another, wrapping past midnight, so
// 23:50 to 00:10 is 20 and not -1420.
double MinutesBetween(double fromHours, double toHours);

}  // namespace di::prayer
