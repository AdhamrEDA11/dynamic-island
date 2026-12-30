#include "ui/PrayerView.h"

#include <cmath>

namespace di::ui {
namespace {

std::wstring Remaining(double minutes, const std::wstring& prefix = L"In ") {
    if (!std::isfinite(minutes) || minutes < 0.0) {
        return L"Time unavailable";
    }
    const int total = static_cast<int>(minutes);
    if (total == 0) {
        return prefix == L"In " ? L"Less than a minute" : prefix + L"<1 min";
    }
    const int hours = total / 60;
    const int rest = total % 60;
    std::wstring result = prefix;
    if (hours) {
        result += std::to_wstring(hours) + L" hr";
    }
    if (rest) {
        result += (hours ? L" " : L"") + std::to_wstring(rest) + L" min";
    }
    return result;
}

}  // namespace

std::wstring FastingText(const prayer::FastingInterval& span) {
    return Remaining(span.remainingMinutes, span.daylight ? L"Iftar in " : L"Fajr in ");
}

PrayerView BuildPrayerView(const prayer::Day& today, const prayer::Day& tomorrow,
                           const prayer::Settings& settings, double localHours,
                           const prayer::Day* yesterday, const prayer::LocalClock& clock) {
    auto moment = prayer::At(today, tomorrow, localHours, yesterday);
    if (clock.zone && std::isfinite(moment.minutesToNext)) {
        const double end = localHours + moment.minutesToNext / 60;
        const double finish = clock.ElapsedHour(end);
        const double start = clock.ElapsedHour(end - moment.spanMinutes / 60);
        if (start <= localHours && finish > localHours) {
            moment.minutesToNext += (finish - end) * 60;
            moment.progress = static_cast<float>((localHours - start) / (finish - start));
        }
    }

    PrayerView view;
    view.arabicName = prayer::ArabicName(moment.next);
    view.countdown = prayer::FormatCountdown(moment.minutesToNext);
    view.progress = moment.progress;
    view.tomorrow = moment.nextIsTomorrow;
    view.remaining = Remaining(moment.minutesToNext);

    const prayer::Day& day = moment.nextIsTomorrow ? tomorrow : today;
    view.nextName = prayer::Name(moment.next);
    view.nextTime = prayer::FormatTime(prayer::TimeOf(day, moment.next));
    view.caption = settings.method->name;

    view.rows.reserve(static_cast<std::size_t>(prayer::kPrayerCount));
    for (int index = 0; index < prayer::kPrayerCount; ++index) {
        const auto prayer = static_cast<prayer::Prayer>(index);
        const double time = prayer::TimeOf(today, prayer);

        PrayerRow row;
        row.name = prayer::Name(prayer);
        row.time = prayer::FormatTime(time);
        row.isNext = !moment.nextIsTomorrow && index == static_cast<int>(moment.next);
        row.isPast = std::isfinite(time) && time <= localHours;
        view.rows.push_back(std::move(row));
    }

    return view;
}

PrayerView SamplePrayerView() {
    // Cairo on a December day, at ten in the morning: what a preview of the panel
    // should look like.
    prayer::Settings settings;
    settings.coordinates = prayer::Coordinates{30.0444, 31.2357};
    settings.utcOffsetHours = 2.0;
    settings.method = &prayer::EgyptianGeneralAuthority();

    const prayer::Day today = prayer::ComputeDay(2026, 12, 25, settings);
    const prayer::Day tomorrow = prayer::ComputeDay(2026, 12, 26, settings);
    return BuildPrayerView(today, tomorrow, settings, 10.7);
}

}  // namespace di::ui
