#include "media/MediaSource.h"

#include <utility>

namespace di::media {

void ChangeNotifier::SetHandler(std::function<void()> handler) {
    std::function<void()> previous;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        previous = std::move(handler_);
        handler_ = std::move(handler);
    }
    // `previous` is released outside the lock so a handler that owns the
    // notifier cannot deadlock on destruction.
    previous = nullptr;
}

void ChangeNotifier::Notify() {
    std::function<void()> handler;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (pending_ || !handler_) {
            // Either nothing is listening yet or the UI thread has not picked up
            // the last notification. The UI re-reads the whole session list, so
            // dropping this one loses nothing.
            return;
        }
        pending_ = true;
        handler = handler_;
    }

    // Called without the lock: the handler posts a window message, and posting
    // must not be able to block the thread that is reporting the change.
    handler();
}

void ChangeNotifier::Acknowledge() {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_ = false;
}

bool ChangeNotifier::IsPending() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pending_;
}

}  // namespace di::media
