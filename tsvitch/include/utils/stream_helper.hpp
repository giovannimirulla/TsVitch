#pragma once

#include <algorithm>
#include <cctype>
#include <string>

#include "api/tsvitch/result/home_live_result.h"

namespace tsvitch {

inline bool isXtreamSeriesPlaceholder(const std::string& url) { return url.rfind("xtream-series://", 0) == 0; }

// Whether a channel is a broadcast, that can be neither downloaded nor resumed, rather than a movie or an episode.
// The type is set by the playlist parsers; HLS playlists are never a single downloadable file.
inline bool isLiveStream(const LiveM3u8& channel) {
    std::string path = channel.url.substr(0, channel.url.find_first_of("?#"));
    std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return std::tolower(c); });
    if (path.size() >= 5 && path.compare(path.size() - 5, 5, ".m3u8") == 0) return true;
    if (channel.type != 0) return false;
    // Favorites and history saved before the type was detected
    for (const char* marker : {"/movie/", "/series/"})
        if (path.find(marker) != std::string::npos) return false;
    for (const char* extension : {".mp4", ".mkv", ".avi", ".mov", ".webm", ".m4v"}) {
        const std::string suffix(extension);
        if (path.size() >= suffix.size() && path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0)
            return false;
    }
    return true;
}

}  // namespace tsvitch
