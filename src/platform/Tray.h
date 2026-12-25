#pragma once

#include <string>

namespace di::platform {

// The notification-area icon.
//
// The menu itself is built by the application, which is the only place that
// knows what the items should do; this class owns the icon's lifetime.
class TrayIcon {
public:
    TrayIcon() = default;
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    // `callbackMessage` is sent to `owner` for clicks on the icon, with the mouse
    // message in the low word of lParam.
    bool Add(void* owner, unsigned int callbackMessage, const std::wstring& tooltip);
    void Remove();
    void SetTooltip(const std::wstring& tooltip);

    // Shows a notification balloon.
    //
    // Windows 10 and 11 render this as a system notification, and unlike a WinRT
    // toast it needs no AppUserModelID, so the portable build can use it without
    // writing a shortcut anywhere.
    bool ShowBalloon(const std::wstring& title, const std::wstring& text);

    bool IsAdded() const { return added_; }

    // The icon Windows was given, for the self test to inspect.
    void* IconHandle() const { return icon_; }

private:
    void* icon_ = nullptr;
    void* owner_ = nullptr;
    unsigned int callback_ = 0;
    bool added_ = false;
};

// An icon drawn from the island's own shape, so the tray entry matches the
// widget instead of borrowing a stock Windows icon. The caller owns the handle
// and frees it with DestroyIcon.
void* CreateIslandIcon(int size);

}  // namespace di::platform
