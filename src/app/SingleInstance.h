#pragma once

#include <string_view>

namespace di {

// One named mutex per logged-in user keeps a second copy of the widget from
// starting. Windows releases the mutex when the process exits, however it exits.
class SingleInstance {
public:
    SingleInstance() = default;
    ~SingleInstance();

    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;

    // Creates (or opens) the named mutex. Returns true when this process is the
    // first instance; false when another instance already owns it.
    bool Acquire(std::wstring_view name);

    // Brings the window of the running instance to the front.
    // Returns false when no such window answers, for example while it is starting.
    static bool ActivateExistingWindow(std::wstring_view windowClass);

private:
    void* mutex_ = nullptr;
};

}  // namespace di
