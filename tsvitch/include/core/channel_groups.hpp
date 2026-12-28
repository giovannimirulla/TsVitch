#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/playlist_parser.hpp"

// Contents of the live TV list, without any UI dependency, so it can be unit tested (see tests/).
namespace tsvitch {

enum class GroupKind { ALL, FAVORITES, CATEGORY };

struct ChannelGroup {
    GroupKind kind = GroupKind::CATEGORY;
    std::string name;  // of the category, empty for the channels without one
    size_t count = 0;
};

using IsCategoryLocked = std::function<bool(const std::string& category)>;

// All the channels and the favorites, followed by the given categories.
// The channels of a locked category are only counted in the category itself.
std::vector<ChannelGroup> liveGroups(const LiveM3u8ListResult& channels, const std::vector<std::string>& categories,
                                     const LiveM3u8ListResult& favorites, const IsCategoryLocked& isLocked);

LiveM3u8ListResult channelsOfGroup(const LiveM3u8ListResult& channels, const ChannelGroup& group,
                                   const LiveM3u8ListResult& favorites, const IsCategoryLocked& isLocked);

// The most recent channel of the history that is still in the list, nullptr when there is none.
// The result points to an element of channels.
const LiveM3u8* lastWatched(const LiveM3u8ListResult& history, const LiveM3u8ListResult& channels,
                            const std::function<bool(const LiveM3u8& channel)>& isHidden);

}  // namespace tsvitch
