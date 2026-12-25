#include "platform/Autostart.h"

#include <windows.h>

#include <string>

namespace di::platform {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValueName[] = L"DynamicIsland";

std::wstring ExecutablePath() {
    std::wstring path(MAX_PATH, L'\0');

    for (int attempt = 0; attempt < 4; ++attempt) {
        const DWORD length =
            GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) {
            return {};
        }
        if (length < path.size() - 1) {
            path.resize(length);
            return path;
        }
        path.resize(path.size() * 2);
    }

    return {};
}

}  // namespace

bool IsStartWithWindowsEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }

    wchar_t buffer[1024] = {};
    DWORD size = static_cast<DWORD>(sizeof(buffer));
    DWORD type = 0;
    const LSTATUS status =
        RegQueryValueExW(key, kValueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer), &size);
    RegCloseKey(key);

    if (status != ERROR_SUCCESS || type != REG_SZ || size < sizeof(wchar_t)) {
        return false;
    }

    return buffer[0] != L'\0';
}

bool SetStartWithWindowsEnabled(bool enabled, std::string* error) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        if (error != nullptr) {
            *error = "cannot open the Run key (error " + std::to_string(GetLastError()) + ")";
        }
        return false;
    }

    LSTATUS status = ERROR_SUCCESS;
    if (enabled) {
        const std::wstring executable = ExecutablePath();
        if (executable.empty()) {
            RegCloseKey(key);
            if (error != nullptr) {
                *error = "cannot read the path of the running executable";
            }
            return false;
        }

        // Quoted so a path with spaces still starts correctly.
        const std::wstring value = L"\"" + executable + L"\"";
        status = RegSetValueExW(key, kValueName, 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(value.c_str()),
                                static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    } else {
        status = RegDeleteValueW(key, kValueName);
        if (status == ERROR_FILE_NOT_FOUND) {
            status = ERROR_SUCCESS;  // Already off.
        }
    }

    RegCloseKey(key);

    if (status != ERROR_SUCCESS) {
        if (error != nullptr) {
            *error = "the Run entry could not be updated (error " + std::to_string(status) + ")";
        }
        return false;
    }

    if (error != nullptr) {
        error->clear();
    }
    return true;
}

}  // namespace di::platform
