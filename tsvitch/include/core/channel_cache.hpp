#pragma once

#include <string>

#include "core/playlist_parser.hpp"

namespace tsvitch {

// Compact on-disk copy of a playlist. The source is stored with it, so a cache written for another
// playlist or account is never served.
class ChannelCache {
public:
    explicit ChannelCache(std::string path) : path(std::move(path)) {}

    bool save(const std::string& source, const Playlist& playlist, long long now) const;

    // Returns false when missing, damaged or written for another source. age is in seconds.
    bool load(const std::string& source, long long now, Playlist& playlist, long long& age) const;

    void remove() const;

private:
    std::string path;
};

}  // namespace tsvitch
