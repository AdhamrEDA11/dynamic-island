#include "prayer/Adhkar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <span>

namespace di::prayer {
namespace {
using namespace std::chrono;
using namespace std::literals::string_view_literals;

// Keep full phrases in logical reading order. The renderer shapes them as RTL.
constexpr std::array daily{
    L"لا إله إلا الله"sv,
    L"صلِّ على النبي"sv,
    L"لا إله إلا الله، محمد رسول الله"sv,
    L"لا إله إلا أنت سبحانك إني كنت من الظالمين"sv,
    L"سبحان الله وبحمده"sv,
    L"سبحان الله العظيم"sv,
    L"الحمد لله"sv,
    L"الله أكبر"sv,
    L"أستغفر الله وأتوب إليه"sv,
    L"لا حول ولا قوة إلا بالله"sv,
    L"اللهم صلِّ وسلِّم على نبينا محمد"sv,
    L"ربنا تقبل منا إنك أنت السميع العليم"sv,
};

// Seasonal supplications are prompts, with no prescribed count or reward.
constexpr std::array ramadan{
    L"اللهم إنك عفو تحب العفو فاعف عني"sv,
    L"اللهم أعنّي على صيام رمضان وقيامه"sv,
    L"اللهم تقبل منا الصيام والقيام"sv,
    L"اللهم اجعلنا من عتقائك من النار"sv,
    L"اللهم اغفر لنا وارحمنا في رمضان"sv,
    L"اللهم ارزقنا قيام ليلة القدر"sv,
};
constexpr std::array dhulHijjah{
    L"الله أكبر الله أكبر لا إله إلا الله"sv,
    L"الله أكبر الله أكبر ولله الحمد"sv,
};

// One seasonal reminder, then an equal share of the daily ones. Each text
// appears once per cycle. Only views into read-only program data are stored.
template <std::size_t count>
constexpr auto Cycle(const std::array<std::wstring_view, count>& special) {
    static_assert(daily.size() % count == 0);
    std::array<std::wstring_view, daily.size() + count> out{};
    std::size_t at = 0;
    for (std::size_t i = 0; i < daily.size(); ++i) {
        constexpr auto step = daily.size() / count;
        if (i % step == 0) out[at++] = special[i / step];
        out[at++] = daily[i];
    }
    return out;
}
constexpr auto ramadanCycle = Cycle(ramadan);
constexpr auto dhulHijjahCycle = Cycle(dhulHijjah);

std::span<const std::wstring_view> Entries(Season season) {
    switch (season) {
        case Season::Ramadan: return ramadanCycle;
        case Season::DhulHijjah: return dhulHijjahCycle;
        case Season::Daily: return daily;
        default: return {};
    }
}

// Umm al-Qura calendar dates, AH 1440–1500. Each row contains the first
// civil day of Ramadan, Shawwal and Dhul Hijjah. Converted offline with
// HijriDate 2.7.0 (Mohammed Alshehri, https://github.com/dralshehri/hijridate).
// The application needs neither a locale pack nor a network request.
struct Dates {
    sys_days ramadanStart, shawwalStart, dhulHijjahStart;
};
constexpr Dates calendar[]{
    {2019y/5/6, 2019y/6/4, 2019y/8/2},
    {2020y/4/24, 2020y/5/24, 2020y/7/22},
    {2021y/4/13, 2021y/5/13, 2021y/7/11},
    {2022y/4/2, 2022y/5/2, 2022y/6/30},
    {2023y/3/23, 2023y/4/21, 2023y/6/19},
    {2024y/3/11, 2024y/4/10, 2024y/6/7},
    {2025y/3/1, 2025y/3/30, 2025y/5/28},
    {2026y/2/18, 2026y/3/20, 2026y/5/18},
    {2027y/2/8, 2027y/3/9, 2027y/5/7},
    {2028y/1/28, 2028y/2/26, 2028y/4/26},
    {2029y/1/16, 2029y/2/14, 2029y/4/15},
    {2030y/1/5, 2030y/2/4, 2030y/4/4},
    {2030y/12/26, 2031y/1/24, 2031y/3/24},
    {2031y/12/15, 2032y/1/14, 2032y/3/13},
    {2032y/12/4, 2033y/1/2, 2033y/3/2},
    {2033y/11/23, 2033y/12/23, 2034y/2/20},
    {2034y/11/12, 2034y/12/12, 2035y/2/9},
    {2035y/11/1, 2035y/12/1, 2036y/1/29},
    {2036y/10/20, 2036y/11/19, 2037y/1/17},
    {2037y/10/10, 2037y/11/8, 2038y/1/7},
    {2038y/9/30, 2038y/10/29, 2038y/12/27},
    {2039y/9/19, 2039y/10/19, 2039y/12/17},
    {2040y/9/7, 2040y/10/7, 2040y/12/5},
    {2041y/8/28, 2041y/9/26, 2041y/11/25},
    {2042y/8/17, 2042y/9/15, 2042y/11/14},
    {2043y/8/6, 2043y/9/4, 2043y/11/3},
    {2044y/7/26, 2044y/8/24, 2044y/10/22},
    {2045y/7/15, 2045y/8/14, 2045y/10/12},
    {2046y/7/5, 2046y/8/3, 2046y/10/1},
    {2047y/6/24, 2047y/7/24, 2047y/9/21},
    {2048y/6/12, 2048y/7/12, 2048y/9/10},
    {2049y/6/2, 2049y/7/1, 2049y/8/30},
    {2050y/5/22, 2050y/6/20, 2050y/8/19},
    {2051y/5/11, 2051y/6/10, 2051y/8/8},
    {2052y/4/30, 2052y/5/29, 2052y/7/27},
    {2053y/4/20, 2053y/5/19, 2053y/7/17},
    {2054y/4/9, 2054y/5/9, 2054y/7/6},
    {2055y/3/29, 2055y/4/28, 2055y/6/26},
    {2056y/3/17, 2056y/4/16, 2056y/6/14},
    {2057y/3/6, 2057y/4/5, 2057y/6/3},
    {2058y/2/24, 2058y/3/25, 2058y/5/23},
    {2059y/2/14, 2059y/3/15, 2059y/5/13},
    {2060y/2/3, 2060y/3/4, 2060y/5/1},
    {2061y/1/23, 2061y/2/21, 2061y/4/21},
    {2062y/1/12, 2062y/2/10, 2062y/4/11},
    {2063y/1/1, 2063y/1/30, 2063y/3/31},
    {2063y/12/21, 2064y/1/20, 2064y/3/19},
    {2064y/12/9, 2065y/1/8, 2065y/3/8},
    {2065y/11/29, 2065y/12/28, 2066y/2/25},
    {2066y/11/19, 2066y/12/18, 2067y/2/15},
    {2067y/11/8, 2067y/12/8, 2068y/2/4},
    {2068y/10/27, 2068y/11/26, 2069y/1/24},
    {2069y/10/16, 2069y/11/15, 2070y/1/13},
    {2070y/10/5, 2070y/11/4, 2071y/1/2},
    {2071y/9/25, 2071y/10/24, 2071y/12/22},
    {2072y/9/13, 2072y/10/13, 2072y/12/11},
    {2073y/9/3, 2073y/10/2, 2073y/11/30},
    {2074y/8/23, 2074y/9/22, 2074y/11/20},
    {2075y/8/13, 2075y/9/11, 2075y/11/9},
    {2076y/8/1, 2076y/8/30, 2076y/10/29},
    {2077y/7/21, 2077y/8/19, 2077y/10/18},
};
}  // namespace

Season AdhkarSeason(std::string_view mode, std::chrono::sys_days date,
                    double localHours, double maghrib) {
    using namespace std::chrono;
    if (mode == "off") return Season::Off;
    if (mode == "daily") return Season::Daily;
    if (mode == "ramadan") return Season::Ramadan;
    if (mode == "dhul_hijjah") return Season::DhulHijjah;

    // A Hijri evening belongs to the following civil day. At high latitudes
    // with no Maghrib, fall back to the change of the local calendar date.
    if (std::isfinite(maghrib) && maghrib > 0 && maghrib < 24 && localHours >= maghrib)
        date += days{1};
    const auto end = std::upper_bound(std::begin(calendar), std::end(calendar), date,
        [](sys_days day, const Dates& row) { return day < row.ramadanStart; });
    if (end == std::begin(calendar)) return Season::Daily;
    const auto& year = *std::prev(end);
    if (date < year.shawwalStart) return Season::Ramadan;
    if (date >= year.dhulHijjahStart && date < year.dhulHijjahStart + days{10})
        return Season::DhulHijjah;
    return Season::Daily;
}

void Adhkar::Next(Season season) {
    const auto entries = Entries(season);
    if (season != current_.season) next_ = 0;
    if (entries.empty()) {
        current_ = {};
        return;
    }
    if (entries[next_] == current_.text) next_ = (next_ + 1) % entries.size();
    current_ = {entries[next_], season};
    next_ = (next_ + 1) % entries.size();
}

}  // namespace di::prayer
