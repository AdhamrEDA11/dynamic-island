#pragma once

#include <string>

namespace di::notify {

// The identity Windows files this program's notifications under. The installer
// writes the same id onto the Start menu shortcut; the program also registers it
// at startup, so a copy that was never installed - a folder unzipped from the
// portable build - can raise a toast too.
inline constexpr wchar_t kAppUserModelId[] = L"AdhamReda.DynamicIsland";

// Where that identity lives in the registry.
std::wstring IdentityKeyPath();

// Claims the identity for this process and registers it with a display name and
// an icon, so Windows can attribute a notification to the program.
void RegisterIdentity(const std::wstring& displayName, const std::wstring& iconPath);

// The XML a toast is built from: the title, then the body, with anything that
// looks like markup escaped so a title can never break the document.
std::wstring ToastXml(const std::wstring& title, const std::wstring& body);

// A word for the value Windows reports for this program's notifications, so a
// log line can say why a toast was refused instead of leaving it a mystery.
// Kept as a plain function over the raw number so it can be tested without a
// notification system to ask.
std::string NotificationSettingName(int setting);

// What Windows says about toasts for this program right now.
std::string ToastSettingName();

// True when Windows will accept a toast from this program right now. False on a
// system with notifications switched off, or where the identity was never
// registered, which is the caller's cue to use the tray balloon instead.
bool ToastAvailable();

// Shows a toast. Returns false when it could not be shown.
bool ShowToast(const std::wstring& title, const std::wstring& body);

// True when a toast whose body is this text is sitting in the notification
// history, which is where Windows files what it actually showed. Used by the
// self test: it is the one way to check a notification without eyes.
bool ToastInHistory(const std::wstring& body);

}  // namespace di::notify
