#include "app/SingleInstance.h"

#include <windows.h>

#include <string>

namespace di {

SingleInstance::~SingleInstance() {
    if (mutex_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(mutex_));
        mutex_ = nullptr;
    }
}

bool SingleInstance::Acquire(std::wstring_view name) {
    const std::wstring mutexName(name);
    HANDLE handle = CreateMutexW(nullptr, FALSE, mutexName.c_str());
    if (handle == nullptr) {
        // Without a mutex the safest choice is to let the instance run: refusing
        // to start is worse than allowing a duplicate window.
        return true;
    }

    const bool alreadyRunning = GetLastError() == ERROR_ALREADY_EXISTS;
    if (alreadyRunning) {
        CloseHandle(handle);
        return false;
    }

    mutex_ = handle;
    return true;
}

bool SingleInstance::ActivateExistingWindow(std::wstring_view windowClass) {
    const std::wstring className(windowClass);
    HWND window = FindWindowW(className.c_str(), nullptr);
    if (window == nullptr) {
        return false;
    }

    if (IsIconic(window)) {
        ShowWindow(window, SW_RESTORE);
    }
    SetForegroundWindow(window);
    return true;
}

}  // namespace di
