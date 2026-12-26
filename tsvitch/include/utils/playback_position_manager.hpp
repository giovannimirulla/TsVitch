#pragma once

#include <cstdint>
#include <string>

// Remembers where a movie or an episode was left, by URL
namespace tsvitch::PlaybackPositionManager {

// Forgets the position when the video is at the beginning or almost finished
void savePosition(const std::string& url, int64_t position, int64_t duration);

// Seconds, 0 when unknown
int64_t getPosition(const std::string& url);

}  // namespace tsvitch::PlaybackPositionManager
