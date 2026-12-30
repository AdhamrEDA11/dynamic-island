// Tests for the notification the adhan rides on.
//
// A toast cannot be shown on a build machine, so what is tested here is the part
// that can be wrong in a way a person would see: the document Windows is handed,
// and the identity the installer and the program have to agree on.

#include <catch2/catch.hpp>

#include <string>

#include "notify/Toast.h"

TEST_CASE("a toast carries the title and the body, one line each", "[toast]") {
    const std::wstring xml = di::notify::ToastXml(L"Fajr 05:16", L"الصلاة خير من النوم");

    // The generic template is the one Windows 10 and 11 draw as a normal toast.
    CHECK(xml.find(L"template=\"ToastGeneric\"") != std::wstring::npos);
    CHECK(xml.find(L"<text>Fajr 05:16</text>") != std::wstring::npos);
    CHECK(xml.find(L"<text>الصلاة خير من النوم</text>") != std::wstring::npos);

    // One toast element, opened and closed once.
    CHECK(xml.rfind(L"<toast>", 0) == 0);
    CHECK(xml.find(L"</toast>") == xml.size() - std::wstring(L"</toast>").size());
}

TEST_CASE("a title with markup in it is escaped, never parsed", "[toast]") {
    const std::wstring xml = di::notify::ToastXml(L"Fajr & <Dhuhr>", L"it's \"late\"");

    CHECK(xml.find(L"Fajr &amp; &lt;Dhuhr&gt;") != std::wstring::npos);
    CHECK(xml.find(L"it&apos;s &quot;late&quot;") != std::wstring::npos);
    // The raw markup is gone, so a title cannot open an element of its own.
    CHECK(xml.find(L"<Dhuhr>") == std::wstring::npos);
}

TEST_CASE("the log says why Windows will or will not take a toast", "[toast]") {
    using di::notify::NotificationSettingName;

    // The numbers are Windows.UI.Notifications.NotificationSetting.
    CHECK(NotificationSettingName(0) == "enabled");
    CHECK(NotificationSettingName(1) == "disabled for this application");
    CHECK(NotificationSettingName(2) == "disabled for this user");
    CHECK(NotificationSettingName(3) == "disabled by group policy");
    CHECK(NotificationSettingName(4) == "disabled by the manifest");
    // A value from a newer Windows is reported as itself, not guessed at.
    CHECK(NotificationSettingName(9) == "unknown (9)");
}

TEST_CASE("the notification identity is the one the installer writes", "[toast]") {
    CHECK(std::wstring(di::notify::kAppUserModelId) == L"AdhamReda.DynamicIsland");
    CHECK(di::notify::IdentityKeyPath() ==
          L"Software\\Classes\\AppUserModelId\\AdhamReda.DynamicIsland");
}

TEST_CASE("only the adhan player may make a sound for a reminder", "[toast]") {
    const auto xml = di::notify::ToastXml(L"Fajr", L"05:16");
    CHECK(xml.find(L"<audio silent=\"true\"/>") != std::wstring::npos);
}
