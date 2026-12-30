// Tests for the adhan reminders: what fires, when, once, and quietly.
//
// The scheduler is driven by a plain "what time is it" number, so a laptop that
// slept through a prayer, a clock that ticks twice and a daylight saving change
// are all ordinary cases here rather than things to hope about on a real machine.

#include <catch2/catch.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "notify/DemoSounds.h"
#include "notify/Reminders.h"
#include "notify/SoundFiles.h"
#include "prayer/PrayerSchedule.h"
#include "prayer/PrayerTimes.h"

namespace {

using di::notify::Event;
using di::notify::Schedule;
using di::notify::Settings;
using di::prayer::Prayer;

TEST_CASE("the next wake follows the clock, silent tiles and early alerts", "[reminders]") {
    Schedule clock;
    Settings settings;
    const di::prayer::Day day{5.005, 6.005, 12, 15, 18, 21};
    settings.minutesBefore[0] = 5;
    clock.SetDay(20261222, day, day, settings);
    CHECK(clock.NextWakeMilliseconds(10.0) == 60016);
    CHECK(clock.NextWakeMilliseconds(5.0 - 5.0 / 60) == Approx(18016).margin(1));
    CHECK(clock.NextWakeMilliseconds(6.0) == Approx(18016).margin(1));
    CHECK(clock.NextWakeMilliseconds(24.0 - 0.25 / 3600) == Approx(266).margin(1));
    settings.enabled = false;
    clock.SetDay(20261222, day, day, settings);
    CHECK(clock.NextWakeMilliseconds(5.0 - 5.0 / 60) == Approx(60016).margin(1));
    CHECK(clock.NextWakeMilliseconds(5.0) == Approx(18016).margin(1));
}

di::prayer::Settings Cairo(double utcOffset) {
    di::prayer::Settings settings;
    settings.coordinates = di::prayer::Coordinates{30.0444, 31.2357};
    settings.utcOffsetHours = utcOffset;
    settings.method = &di::prayer::EgyptianGeneralAuthority();
    return settings;
}

// A schedule for Cairo on 25 December 2026: Fajr 05:16, Dhuhr 11:55, Maghrib
// 17:02, Isha 18:25.
Schedule CairoSchedule(const Settings& settings) {
    const di::prayer::Settings times = Cairo(2.0);
    Schedule schedule;
    schedule.SetDay(20261225, di::prayer::ComputeDay(2026, 12, 25, times),
                    di::prayer::ComputeDay(2026, 12, 26, times), settings);
    return schedule;
}

std::size_t CountFor(const std::vector<Event>& events, Prayer prayer) {
    std::size_t count = 0;
    for (const Event& event : events) {
        if (event.prayer == prayer && !event.isBefore) {
            ++count;
        }
    }
    return count;
}

}  // namespace

TEST_CASE("the adhan fires once at the prayer's own minute", "[reminders]") {
    Schedule schedule = CairoSchedule(Settings{});

    // 05:16:30, half a minute after Fajr.
    const std::vector<Event> events = schedule.Take(5.0 + 16.0 / 60.0 + 0.5 / 3600.0);
    REQUIRE(CountFor(events, Prayer::Fajr) == 1);
    CHECK(events.front().silent == false);
    CHECK(events.front().minutesLate == 0);

    // The timer runs again a second later and must not repeat it.
    CHECK(CountFor(schedule.Take(5.0 + 17.0 / 60.0), Prayer::Fajr) == 0);
    CHECK(schedule.Fired(Prayer::Fajr, false));
}

TEST_CASE("nothing fires a minute before the prayer", "[reminders]") {
    Schedule schedule = CairoSchedule(Settings{});

    const std::vector<Event> events = schedule.Take(5.0 + 15.0 / 60.0);
    CHECK(CountFor(events, Prayer::Fajr) == 0);
    CHECK_FALSE(schedule.Fired(Prayer::Fajr, false));
}

TEST_CASE("the early reminder fires before the prayer, once", "[reminders]") {
    Settings settings;
    settings.minutesBefore[static_cast<std::size_t>(Prayer::Dhuhr)] = 15;
    Schedule schedule = CairoSchedule(settings);

    // Dhuhr is 11:55, so the early reminder is 11:40.
    const std::vector<Event> early = schedule.Take(11.0 + 40.0 / 60.0);
    REQUIRE(early.size() == 1);
    CHECK(early.front().prayer == Prayer::Dhuhr);
    CHECK(early.front().isBefore);
    CHECK(early.front().minutesUntilPrayer == 15);

    Schedule asleep = CairoSchedule(settings);
    // Exactly two minutes late, measured from the unrounded schedule.
    const auto delayed = asleep.Take(early.front().prayerTime - 13.0 / 60.0);
    REQUIRE(delayed.size() == 1);
    CHECK(delayed.front().minutesUntilPrayer == 13);

    // The prayer itself still fires at its own time.
    const std::vector<Event> atPrayer = schedule.Take(11.0 + 55.0 / 60.0);
    REQUIRE(atPrayer.size() == 1);
    CHECK(atPrayer.front().prayer == Prayer::Dhuhr);
    CHECK_FALSE(atPrayer.front().isBefore);
}

TEST_CASE("a machine that slept through a prayer fires it late, then stops", "[reminders]") {
    Settings settings;
    settings.graceMinutes = 2;

    Schedule prompt = CairoSchedule(settings);
    // Asleep through Fajr, awake one minute later: still worth saying.
    const std::vector<Event> late = prompt.Take(5.0 + 17.0 / 60.0);
    REQUIRE(CountFor(late, Prayer::Fajr) == 1);
    CHECK(late.front().minutesLate == 1);

    Schedule stale = CairoSchedule(settings);
    // Awake ten minutes after Fajr: the moment has gone.
    const std::vector<Event> missed = stale.Take(5.0 + 26.0 / 60.0);
    CHECK(CountFor(missed, Prayer::Fajr) == 0);
}

TEST_CASE("quiet hours and silent mode keep the reminder but drop the sound", "[reminders]") {
    Settings quiet;
    quiet.quiet.enabled = true;
    quiet.quiet.startMinutes = 22 * 60;
    quiet.quiet.endMinutes = 6 * 60;

    // Isha at 18:25 is outside the window and sounds.
    Schedule evening = CairoSchedule(quiet);
    const std::vector<Event> isha = evening.Take(18.0 + 25.0 / 60.0);
    REQUIRE(CountFor(isha, Prayer::Isha) == 1);
    CHECK(isha.front().silent == false);

    // Fajr at 05:16 is inside it and does not.
    Schedule morning = CairoSchedule(quiet);
    const std::vector<Event> fajr = morning.Take(5.0 + 16.0 / 60.0);
    REQUIRE(CountFor(fajr, Prayer::Fajr) == 1);
    CHECK(fajr.front().silent);

    // Silent mode does the same at any hour.
    Settings silent;
    silent.silentMode = true;
    Schedule anyTime = CairoSchedule(silent);
    const std::vector<Event> noon = anyTime.Take(11.0 + 55.0 / 60.0);
    REQUIRE(CountFor(noon, Prayer::Dhuhr) == 1);
    CHECK(noon.front().silent);
}

TEST_CASE("a prayer switched off never fires", "[reminders]") {
    Settings settings;
    settings.perPrayer[static_cast<std::size_t>(Prayer::Fajr)] = false;
    Schedule schedule = CairoSchedule(settings);

    CHECK(CountFor(schedule.Take(5.0 + 16.0 / 60.0), Prayer::Fajr) == 0);
    // Everything else is untouched.
    CHECK(CountFor(schedule.Take(18.0 + 25.0 / 60.0), Prayer::Isha) == 1);
}

TEST_CASE("reminders switched off entirely do nothing", "[reminders]") {
    Settings settings;
    settings.enabled = false;
    Schedule schedule = CairoSchedule(settings);

    CHECK(schedule.Take(5.0 + 16.0 / 60.0).empty());
    CHECK(schedule.Take(11.0 + 55.0 / 60.0).empty());
    CHECK(schedule.NextDueAfter(0.0) < 0.0);
}

TEST_CASE("a new day clears yesterday's record", "[reminders]") {
    Settings settings;
    Schedule schedule = CairoSchedule(settings);
    REQUIRE(CountFor(schedule.Take(5.0 + 16.0 / 60.0), Prayer::Fajr) == 1);

    const di::prayer::Settings times = Cairo(2.0);
    const di::prayer::Day second = di::prayer::ComputeDay(2026, 12, 26, times);
    schedule.SetDay(20261226, second, di::prayer::ComputeDay(2026, 12, 27, times), settings);

    CHECK_FALSE(schedule.Fired(Prayer::Fajr, false));
    // The next day's Fajr is a minute later, and it fires on its own minute.
    CHECK(CountFor(schedule.Take(second.fajr + 0.5 / 3600.0), Prayer::Fajr) == 1);
}

TEST_CASE("the next reminder is the soonest one left", "[reminders]") {
    Settings settings;
    settings.minutesBefore[static_cast<std::size_t>(Prayer::Dhuhr)] = 10;
    Schedule schedule = CairoSchedule(settings);

    // Just after Fajr, the next thing is Dhuhr's early reminder at 11:45.
    const double next = schedule.NextDueAfter(5.0 + 20.0 / 60.0);
    CHECK(next == Approx(11.0 + 45.0 / 60.0).margin(0.01));

    // Late at night the next one is tomorrow's Fajr, a little after five.
    const double overnight = schedule.NextDueAfter(23.5);
    CHECK(overnight > 5.0);
    CHECK(overnight < 5.5);
}

TEST_CASE("the sound for a prayer is picked by name, then as the only file", "[reminders]") {
    using di::notify::ChooseSoundFile;
    using di::notify::IsSupportedSoundFile;

    const std::vector<std::wstring> many{
        L"C:\\island\\sounds\\adhan-maghrib.mp3",
        L"C:\\island\\sounds\\fajr.mp3",
        L"C:\\island\\sounds\\isha.wav",
    };
    CHECK(ChooseSoundFile(many, Prayer::Fajr) == L"C:\\island\\sounds\\fajr.mp3");
    CHECK(ChooseSoundFile(many, Prayer::Maghrib) == L"C:\\island\\sounds\\adhan-maghrib.mp3");
    CHECK(ChooseSoundFile(many, Prayer::Isha) == L"C:\\island\\sounds\\isha.wav");
    // Nothing named after Dhuhr, and more than one file: no guess.
    CHECK(ChooseSoundFile(many, Prayer::Dhuhr).empty());

    const std::vector<std::wstring> one{L"C:\\island\\sounds\\adhan.mp3"};
    CHECK(ChooseSoundFile(one, Prayer::Dhuhr) == L"C:\\island\\sounds\\adhan.mp3");
    CHECK(di::notify::ChooseSharedSound(many, {}).empty());
    CHECK(di::notify::ChooseSharedSound(one, {}) == one.front());

    CHECK(ChooseSoundFile({}, Prayer::Fajr).empty());

    // Case does not matter.
    const std::vector<std::wstring> mixed{L"C:\\island\\sounds\\FAJR.MP3"};
    CHECK(ChooseSoundFile(mixed, Prayer::Fajr) == L"C:\\island\\sounds\\FAJR.MP3");

    CHECK(IsSupportedSoundFile(L"a.mp3"));
    CHECK(IsSupportedSoundFile(L"a.M4A"));
    CHECK(IsSupportedSoundFile(L"a.flac"));
    CHECK_FALSE(IsSupportedSoundFile(L"a.txt"));
    CHECK_FALSE(IsSupportedSoundFile(L"a"));
}

TEST_CASE("the sound the user chose wins while the file is still there", "[reminders]") {
    using di::notify::ChooseSoundFile;

    // A real file, because the choice is a path the program has to open later.
    const std::filesystem::path chosen =
        std::filesystem::temp_directory_path() / "dynamic-island-chosen-adhan.mp3";
    {
        std::ofstream file(chosen, std::ios::out | std::ios::trunc | std::ios::binary);
        file << "not really audio";
    }

    const std::vector<std::wstring> many{
        L"C:\\island\\sounds\\fajr.mp3",
        L"C:\\island\\sounds\\isha.wav",
    };

    // The choice beats the prayer's own name in the folder.
    CHECK(ChooseSoundFile(many, Prayer::Fajr, chosen.wstring()) == chosen.wstring());

    // A choice that has since been moved or deleted falls back to the folder,
    // rather than leaving the prayer silent.
    std::error_code ignored;
    std::filesystem::remove(chosen, ignored);
    CHECK(ChooseSoundFile(many, Prayer::Fajr, chosen.wstring()) == L"C:\\island\\sounds\\fajr.mp3");

    // A file the adhan cannot decode is not a choice at all.
    CHECK(ChooseSoundFile(many, Prayer::Fajr, L"C:\\notes.txt") ==
          L"C:\\island\\sounds\\fajr.mp3");

    // No folder files and a live choice still plays.
    const std::filesystem::path only =
        std::filesystem::temp_directory_path() / "dynamic-island-only-adhan.wav";
    {
        std::ofstream file(only, std::ios::out | std::ios::trunc | std::ios::binary);
        file << "not really audio";
    }
    CHECK(ChooseSoundFile({}, Prayer::Isha, only.wstring()) == only.wstring());
    std::filesystem::remove(only, ignored);
}

TEST_CASE("a prayer's own sound wins over the one chosen for every prayer", "[reminders]") {
    using di::notify::ChooseSoundFile;

    const std::filesystem::path directory = std::filesystem::temp_directory_path();
    const std::filesystem::path fajrFile = directory / "dynamic-island-fajr.mp3";
    const std::filesystem::path everyFile = directory / "dynamic-island-every.wav";
    for (const std::filesystem::path& path : {fajrFile, everyFile}) {
        std::ofstream file(path, std::ios::out | std::ios::trunc | std::ios::binary);
        file << "not really audio";
    }

    const std::vector<std::wstring> many{L"C:\\island\\sounds\\isha.wav"};

    // The prayer's own file first, then the one for every prayer.
    CHECK(ChooseSoundFile(many, Prayer::Fajr, fajrFile.wstring(), everyFile.wstring()) ==
          fajrFile.wstring());
    // A prayer with no file of its own takes the one chosen for every prayer.
    CHECK(ChooseSoundFile(many, Prayer::Dhuhr, {}, everyFile.wstring()) == everyFile.wstring());
    CHECK(di::notify::ChooseSharedSound(many, everyFile.wstring()) == everyFile.wstring());
    // Neither: the folder's own rule still applies.
    CHECK(ChooseSoundFile(many, Prayer::Isha, {}, {}) == L"C:\\island\\sounds\\isha.wav");
    // Two files in the folder and no choice: no guess for a prayer that has no
    // file of its own.
    const std::vector<std::wstring> two{L"C:\\island\\sounds\\isha.wav",
                                       L"C:\\island\\sounds\\asr.wav"};
    CHECK(ChooseSoundFile(two, Prayer::Fajr, {}, {}).empty());

    // A prayer's file that has been moved falls back to the shared one rather
    // than to nothing.
    std::error_code ignored;
    std::filesystem::remove(fajrFile, ignored);
    CHECK(ChooseSoundFile(many, Prayer::Fajr, fajrFile.wstring(), everyFile.wstring()) ==
          everyFile.wstring());

    std::filesystem::remove(everyFile, ignored);
}

TEST_CASE("a path survives the trip through the settings file", "[reminders]") {
    using di::notify::FromUtf8;
    using di::notify::ToUtf8;

    const std::wstring path = L"C:\\Users\\adhas\\Music\\Äßñán.mp3";
    CHECK(FromUtf8(ToUtf8(path)) == path);
    CHECK(FromUtf8("").empty());
    CHECK(ToUtf8(L"").empty());
    // Text that is not UTF-8 still comes back as something, rather than as
    // nothing: a hand-edited path must not silently lose the choice.
    CHECK_FALSE(FromUtf8("C:\\sounds\\\xC3.mp3").empty());
}

TEST_CASE("quiet hours read from the settings file", "[reminders]") {
    using di::notify::ParseClockTime;

    CHECK(ParseClockTime("23:00", -1) == 23 * 60);
    CHECK(ParseClockTime("06:30", -1) == 6 * 60 + 30);
    CHECK(ParseClockTime("0:05", -1) == 5);

    // Anything that is not a clock time keeps the caller's fallback rather than
    // silently meaning midnight.
    CHECK(ParseClockTime("", -1) == -1);
    CHECK(ParseClockTime("late", -1) == -1);
    CHECK(ParseClockTime("25:00", -1) == -1);
    CHECK(ParseClockTime("12:75", -1) == -1);

    di::notify::QuietHours quiet;
    quiet.enabled = true;
    quiet.startMinutes = ParseClockTime("23:00", 0);
    quiet.endMinutes = ParseClockTime("06:00", 0);
    CHECK(quiet.Contains(23 * 60 + 30));
    CHECK(quiet.Contains(2 * 60));
    CHECK_FALSE(quiet.Contains(12 * 60));
    CHECK_FALSE(quiet.Contains(6 * 60));
}

TEST_CASE("demo IDs follow a portable copy and never escape the catalog", "[reminders]") {
    using di::notify::ResolveSound;
    const auto folder = std::filesystem::temp_directory_path() / "relocated" / "demos";
    for (const auto& demo : di::notify::kDemoSounds) {
        CHECK(ResolveSound(demo.key, folder) == (folder / demo.file).wstring());
        CHECK(ResolveSound(demo.key, {}).empty());
        CHECK(di::notify::IsSupportedSoundFile(demo.file));
    }
    CHECK(ResolveSound("demo:../other.mp3", folder).empty());
    CHECK(ResolveSound("chosen.wav", folder) == L"chosen.wav");
    CHECK(di::notify::ChooseSoundFile({L"local.wav"}, Prayer::Fajr, {},
          ResolveSound("demo:aaqib-azeez", folder)) == L"local.wav");
}

TEST_CASE("the grace window crosses midnight without firing tomorrow evening early", "[reminders]") {
    Settings settings;
    settings.perPrayer.fill(false);
    settings.perPrayer[5] = true;
    di::prayer::Day late{};
    late.isha = 23.0 + 59.0 / 60.0;
    const double midnight = 0.5 / 60.0;

    Schedule schedule;
    schedule.SetDay(20261231, late, late, settings);
    CHECK(schedule.Take(midnight).empty());
    REQUIRE(CountFor(schedule.Take(late.isha), Prayer::Isha) == 1);
    schedule.SetDay(20270101, late, late, settings);
    CHECK(schedule.Take(midnight).empty());
    CHECK_FALSE(schedule.Fired(Prayer::Isha, false));
    CHECK(CountFor(schedule.Take(late.isha), Prayer::Isha) == 1);

    Schedule asleep;
    asleep.SetDay(20261231, late, late, settings);
    asleep.SetDay(20270101, late, late, settings);
    CHECK(CountFor(asleep.Take(midnight), Prayer::Isha) == 1);
    CHECK(asleep.Take(midnight).empty());
    CHECK(CountFor(asleep.Take(late.isha), Prayer::Isha) == 1);
}

TEST_CASE("a lead reminder before midnight belongs to tomorrow's prayer", "[reminders]") {
    Settings settings;
    settings.perPrayer.fill(false);
    settings.perPrayer[0] = true;
    settings.minutesBefore[0] = 15;
    di::prayer::Day today{}, tomorrow{};
    today.fajr = 0.1;
    tomorrow.fajr = 14.0 / 60.0;
    Schedule schedule;
    schedule.SetDay(20280228, today, tomorrow, settings);
    REQUIRE(CountFor(schedule.Take(today.fajr), Prayer::Fajr) == 1);
    CHECK(schedule.NextDueAfter(23.0) == Approx(24.0 - 1.0 / 60.0));
    CHECK(schedule.Take(23.85).empty());
    const auto early = schedule.Take(23.99);
    REQUIRE(early.size() == 1);
    CHECK(early[0].isBefore);
    CHECK(schedule.NextDueAfter(23.99) == Approx(tomorrow.fajr));
    schedule.SetDay(20280229, tomorrow, today, settings);
    CHECK(schedule.Take(0.0).empty());
    CHECK(CountFor(schedule.Take(tomorrow.fajr), Prayer::Fajr) == 1);
}

TEST_CASE("a late wakeup announces a due prayer only once even with a short lead", "[reminders]") {
    Settings settings;
    settings.minutesBefore[0] = 1;
    di::prayer::Day day{5, 6, 12, 16, 18, 20};
    Schedule schedule;
    schedule.SetDay(20270101, day, day, settings);
    const auto due = schedule.Take(5.0);
    REQUIRE(due.size() == 1);
    CHECK_FALSE(due.front().isBefore);
    CHECK(schedule.Take(5.005).empty());
}

TEST_CASE("the same audio rules apply at start and during playback", "[reminders]") {
    Settings settings;
    settings.quiet = {true, 23 * 60, 6 * 60};
    CHECK(settings.AllowsAudio(Prayer::Isha, 22.999));
    CHECK_FALSE(settings.AllowsAudio(Prayer::Isha, 23.0));
    CHECK_FALSE(settings.AllowsAudio(Prayer::Fajr, 5.999));
    CHECK(settings.AllowsAudio(Prayer::Fajr, 6.0));
    CHECK_FALSE(settings.AllowsAudio(Prayer::Sunrise, 6.0));
    settings.sound = false;
    CHECK_FALSE(settings.AllowsAudio(Prayer::Fajr, 6.0));
    settings.sound = true;
    settings.silentMode = true;
    CHECK_FALSE(settings.AllowsAudio(Prayer::Fajr, 6.0));
    settings.silentMode = false;
    settings.enabled = false;
    CHECK_FALSE(settings.AllowsAudio(Prayer::Fajr, 6.0));
}

TEST_CASE("an early reminder can cross a daylight saving gap", "[reminders]") {
    using namespace std::chrono;
    const sys_days date = 2027y/March/28;
    const auto shift = [=](sys_seconds utc) { return utc < date + hours{2} ? 0.0 : 1.0; };
    const di::prayer::Day day{3.25, 6, 12, 15, 17, 19};
    Settings alerts;
    alerts.minutesBefore[0] = 30;
    alerts.quiet = {true, 0, 120};
    Schedule schedule;
    schedule.SetDay(20270328, day, day, alerts, {date, 0, shift});
    CHECK(schedule.NextDueAfter(1) == Approx(1.75));
    auto early = schedule.Take(1.75);
    REQUIRE(early.size() == 1);
    CHECK(early.front().minutesUntilPrayer == 30);
    CHECK(early.front().silent);
    CHECK(early.front().prayerTime == Approx(3.25));
    schedule.SetDay(20270328, day, day, alerts, {date, 1, shift});
    const auto due = schedule.Take(3.25);
    REQUIRE(due.size() == 1);
    CHECK_FALSE(due.front().isBefore);
    CHECK_FALSE(due.front().silent);
}

TEST_CASE("a full day's lead can cross two midnights in spring", "[reminders]") {
    using namespace std::chrono;
    const sys_days date = 2027y/March/27;
    const auto shift = [=](sys_seconds utc) { return utc < date + hours{26} ? 0.0 : 1.0; };
    const di::prayer::Day day{5, 6, 12, 15, 17, 0.25};
    Settings alerts;
    alerts.minutesBefore[5] = 1440;
    Schedule schedule;
    schedule.SetDay(20270327, day, day, alerts, {date, 0, shift}, &day);
    CHECK(schedule.NextDueAfter(21) == Approx(23.25));
    const auto early = schedule.Take(23.25);
    REQUIRE(early.size() == 1);
    CHECK(early.front().prayer == Prayer::Isha);
    CHECK(early.front().minutesUntilPrayer == 1440);
    schedule.SetDay(20270328, day, day, alerts, {date + days{1}, 0, shift}, &day);
    CHECK(schedule.Take(0.25).size() == 1);
    schedule.SetDay(20270329, day, day, alerts, {date + days{2}, 1, shift}, &day);
    CHECK(schedule.Fired(Prayer::Isha, true));
}

TEST_CASE("an alert in the second repeated hour cannot fire in the first", "[reminders]") {
    using namespace std::chrono;
    const sys_days date = 2027y/October/31;
    const auto shift = [=](sys_seconds utc) { return utc < date + hours{2} ? 1.0 : 0.0; };
    di::prayer::Day day{2.25, 6, 12, 15, 17, 19};
    day.offsets.emplace().fill(0);
    Schedule schedule;
    schedule.SetDay(20271031, day, day, {}, {date, 1, shift});
    CHECK(schedule.Take(2.25).empty());
    schedule.SetDay(20271031, day, day, {}, {date, 0, shift});
    REQUIRE(schedule.Take(2.25).size() == 1);
    CHECK(schedule.Take(2.26).empty());
}
