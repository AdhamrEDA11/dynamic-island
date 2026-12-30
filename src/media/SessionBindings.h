#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace di::media {

// A browser can publish several sessions with the same app id. Bind controls
// to the actual session object. List positions change when another tab closes.
template <typename Session>
class SessionBindings {
public:
    struct Binding {
        std::string appId;
        Session session;
    };

    void Update(const std::vector<Binding>& current) {
        std::map<std::string, Binding> next;
        for (const auto& item : current) {
            const auto match = std::find_if(active_.begin(), active_.end(), [&](const auto& old) {
                return old.second.appId == item.appId && old.second.session == item.session;
            });
            // Never reuse an expired id. A late click may still carry that id.
            const auto id = match == active_.end()
                ? item.appId + "#" + std::to_string(++serial_) : match->first;
            next.emplace(id, item);
        }
        active_.swap(next);
    }

    const std::map<std::string, Binding>& Active() const { return active_; }

private:
    std::uint64_t serial_ = 0;
    std::map<std::string, Binding> active_;
};

}  // namespace di::media
