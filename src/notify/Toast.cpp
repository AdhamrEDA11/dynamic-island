#include "notify/Toast.h"

#include <windows.h>
#include <shobjidl.h>

#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Notifications.h>

#include <string>

#include "app/Log.h"

namespace di::notify {
namespace {

namespace notifications = winrt::Windows::UI::Notifications;
namespace xml = winrt::Windows::Data::Xml::Dom;

std::wstring Escape(const std::wstring& text) {
    std::wstring escaped;
    escaped.reserve(text.size());
    for (const wchar_t character : text) {
        switch (character) {
            case L'&':
                escaped += L"&amp;";
                break;
            case L'<':
                escaped += L"&lt;";
                break;
            case L'>':
                escaped += L"&gt;";
                break;
            case L'"':
                escaped += L"&quot;";
                break;
            case L'\'':
                escaped += L"&apos;";
                break;
            default:
                escaped += character;
                break;
        }
    }
    return escaped;
}

}  // namespace

std::wstring IdentityKeyPath() {
    return std::wstring(L"Software\\Classes\\AppUserModelId\\") + kAppUserModelId;
}

void RegisterIdentity(const std::wstring& displayName, const std::wstring& iconPath) {
    // The process identity first: it is what the taskbar groups the window under
    // and what a notification is attributed to.
    SetCurrentProcessExplicitAppUserModelID(kAppUserModelId);

    HKEY key = nullptr;
    const std::wstring path = IdentityKeyPath();
    if (RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        Log::Warning("the notification identity could not be registered");
        return;
    }

    const auto write = [key](const wchar_t* name, const std::wstring& value) {
        RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    };
    write(L"DisplayName", displayName);
    if (!iconPath.empty()) {
        write(L"IconUri", iconPath);
    }
    RegCloseKey(key);
}

std::wstring ToastXml(const std::wstring& title, const std::wstring& body) {
    // The player owns reminder audio, including the volume and quiet hours.
    return L"<toast><visual><binding template=\"ToastGeneric\">"
           L"<text>" +
           Escape(title) +
           L"</text><text>" +
           Escape(body) +
           L"</text>"
           L"</binding></visual><audio silent=\"true\"/></toast>";
}

std::string NotificationSettingName(int setting) {
    // The values are Windows.UI.Notifications.NotificationSetting, spelled out
    // here so the mapping can be tested without the Windows Runtime.
    switch (setting) {
        case 0:
            return "enabled";
        case 1:
            return "disabled for this application";
        case 2:
            return "disabled for this user";
        case 3:
            return "disabled by group policy";
        case 4:
            return "disabled by the manifest";
        default:
            return "unknown (" + std::to_string(setting) + ")";
    }
}

std::string ToastSettingName() {
    try {
        const notifications::ToastNotifier notifier =
            notifications::ToastNotificationManager::CreateToastNotifier(kAppUserModelId);
        return NotificationSettingName(static_cast<int>(notifier.Setting()));
    } catch (const winrt::hresult_error& error) {
        return "the notification system refused the identity (0x" +
               std::to_string(static_cast<unsigned long>(error.code().value)) + ")";
    }
}

bool ToastAvailable() {
    try {
        const notifications::ToastNotifier notifier =
            notifications::ToastNotificationManager::CreateToastNotifier(kAppUserModelId);
        return notifier != nullptr;
    } catch (const winrt::hresult_error& error) {
        Log::Info("Windows will not take a toast from this program (0x" +
                  std::to_string(static_cast<unsigned long>(error.code().value)) + ")");
        return false;
    }
}

bool ShowToast(const std::wstring& title, const std::wstring& body) {
    try {
        xml::XmlDocument document;
        document.LoadXml(winrt::hstring(ToastXml(title, body)));

        notifications::ToastNotification notification{document};
        // One reminder at a time is enough: a second adhan replaces the first
        // rather than stacking a queue of them.
        notification.Tag(L"adhan");

        notifications::ToastNotificationManager::CreateToastNotifier(kAppUserModelId).Show(
            notification);
        return true;
    } catch (const winrt::hresult_error& error) {
        Log::Warning("the toast could not be shown (0x" +
                     std::to_string(static_cast<unsigned long>(error.code().value)) + ")");
        return false;
    }
}

bool ToastInHistory(const std::wstring& body) {
    try {
        const notifications::ToastNotificationHistory history =
            notifications::ToastNotificationManager::History();
        for (const notifications::ToastNotification& entry : history.GetHistory()) {
            const xml::XmlDocument content = entry.Content();
            const xml::XmlNodeList texts = content.GetElementsByTagName(L"text");
            for (uint32_t index = 0; index < texts.Length(); ++index) {
                if (std::wstring(texts.GetAt(index).InnerText().c_str()) == body) {
                    return true;
                }
            }
        }
        return false;
    } catch (const winrt::hresult_error&) {
        return false;
    }
}

}  // namespace di::notify
