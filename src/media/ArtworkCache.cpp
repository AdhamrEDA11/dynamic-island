#include "media/ArtworkCache.h"

#include <algorithm>
#include <utility>

namespace di::media {

void ArtworkCache::Put(const std::string& key, std::vector<std::uint8_t> bytes) {
    if (key.empty() || bytes.empty() || bytes.size() > kMaxBytes) {
        return;
    }

    const auto existing = entries_.find(key);
    if (existing != entries_.end()) {
        bytes_ -= existing->second.bytes.size();
        existing->second.bytes = std::move(bytes);
        existing->second.stamp = ++clock_;
        bytes_ += existing->second.bytes.size();
        Evict();
        return;
    }

    Entry entry;
    entry.bytes = std::move(bytes);
    entry.stamp = ++clock_;
    bytes_ += entry.bytes.size();
    entries_.emplace(key, std::move(entry));
    Evict();
}

const std::vector<std::uint8_t>* ArtworkCache::Get(const std::string& key) const {
    const auto entry = entries_.find(key);
    return entry == entries_.end() ? nullptr : &entry->second.bytes;
}

bool ArtworkCache::Contains(const std::string& key) const { return entries_.find(key) != entries_.end(); }

void ArtworkCache::MarkUndecodable(const std::string& key) {
    if (key.empty()) {
        return;
    }
    // The bytes are of no use to anyone now, so they go; the key stays on the
    // failure list so the island does not fetch and decode them again.
    const auto entry = entries_.find(key);
    if (entry != entries_.end()) {
        bytes_ -= entry->second.bytes.size();
        entries_.erase(entry);
    }
    undecodable_.insert(key);
}

bool ArtworkCache::IsUndecodable(const std::string& key) const {
    return undecodable_.find(key) != undecodable_.end();
}

void ArtworkCache::Retain(const std::vector<std::string>& keys) {
    const auto keep = [&keys](const std::string& key) {
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    };

    for (auto entry = entries_.begin(); entry != entries_.end();) {
        if (keep(entry->first)) {
            ++entry;
            continue;
        }
        bytes_ -= entry->second.bytes.size();
        entry = entries_.erase(entry);
    }

    // The failure list is kept to the same sessions, so it cannot grow forever.
    for (auto it = undecodable_.begin(); it != undecodable_.end();) {
        it = keep(*it) ? std::next(it) : undecodable_.erase(it);
    }
}

void ArtworkCache::Clear() {
    entries_.clear();
    undecodable_.clear();
    bytes_ = 0;
}

void ArtworkCache::Evict() {
    while (!entries_.empty() && (entries_.size() > kMaxEntries || bytes_ > kMaxBytes)) {
        auto oldest = entries_.begin();
        for (auto entry = entries_.begin(); entry != entries_.end(); ++entry) {
            if (entry->second.stamp < oldest->second.stamp) {
                oldest = entry;
            }
        }
        bytes_ -= oldest->second.bytes.size();
        entries_.erase(oldest);
    }
}

}  // namespace di::media
