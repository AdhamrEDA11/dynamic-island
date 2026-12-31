#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace di::media {

// Holds the artwork bytes the sessions published, keyed by artwork key.
//
// Artwork arrives as an encoded stream (PNG or JPEG, usually a few kilobytes but
// occasionally a full-size cover) and every app that publishes it will publish it
// again for every track. Two things matter: never fetch the same picture twice
// while it is on screen, and never let a week of music leave a cache behind.
//
// Lives on the UI thread: the controller fills it and the renderer reads it, both
// from the thread that owns the window.
class ArtworkCache {
public:
    static constexpr unsigned kThumbnailEdge = 96;
    static constexpr std::size_t kMaxEntries = 3;
    static constexpr std::size_t kMaxBytes = 128u * 1024u;

    // Stores the bytes for `key`, refreshing its recency. Empty bytes and
    // anything larger than the whole budget are ignored: there is nothing useful
    // to draw in either.
    void Put(const std::string& key, std::vector<std::uint8_t> bytes);

    // The bytes for `key`, or nullptr. The pointer is valid until the next Put,
    // Retain or Clear.
    const std::vector<std::uint8_t>* Get(const std::string& key) const;

    bool Contains(const std::string& key) const;

    // Records that these bytes would not decode, so the island stops retrying
    // them on every frame. Apps do publish artwork the Windows Imaging Component
    // refuses, and a retry loop is the difference between a quiet widget and a
    // busy one.
    void MarkUndecodable(const std::string& key);
    bool IsUndecodable(const std::string& key) const;

    // Drops everything no session references any more, keeping the cache in step
    // with the sessions on screen.
    void Retain(const std::vector<std::string>& keys);

    std::size_t Size() const { return entries_.size(); }
    std::size_t Bytes() const { return bytes_; }

    void Clear();

private:
    struct Entry {
        std::vector<std::uint8_t> bytes;
        std::uint64_t stamp = 0;  // higher is more recently used
    };

    void Evict();

    std::map<std::string, Entry> entries_;
    std::set<std::string> undecodable_;
    std::uint64_t clock_ = 0;
    std::size_t bytes_ = 0;
};

}  // namespace di::media
