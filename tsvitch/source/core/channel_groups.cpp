#include "core/channel_groups.hpp"

#include <map>
#include <unordered_map>

namespace tsvitch {

namespace {

// Asks once per category: there may be thousands of channels
class LockedCategories {
public:
    explicit LockedCategories(const IsCategoryLocked& isLocked) : isLocked(isLocked) {}

    bool contains(const std::string& category) {
        auto it = known.find(category);
        if (it == known.end()) it = known.emplace(category, isLocked(category)).first;
        return it->second;
    }

private:
    const IsCategoryLocked& isLocked;
    std::map<std::string, bool> known;
};

using ChannelIndex = std::unordered_map<std::string, const LiveM3u8*>;

ChannelIndex indexByUrl(const LiveM3u8ListResult& channels) {
    ChannelIndex index;
    for (const auto& channel : channels) index.emplace(channel.url, &channel);
    return index;
}

}  // namespace

LiveM3u8ListResult channelsOfGroup(const LiveM3u8ListResult& channels, const ChannelGroup& group,
                                   const LiveM3u8ListResult& favorites, const IsCategoryLocked& isLocked) {
    LiveM3u8ListResult result;
    LockedCategories locked(isLocked);
    switch (group.kind) {
        case GroupKind::ALL:
            for (const auto& channel : channels)
                if (!locked.contains(channel.groupTitle)) result.push_back(channel);
            break;
        case GroupKind::FAVORITES: {
            // What was saved may be out of date: the channel of the playlist is used
            const auto index = indexByUrl(channels);
            for (const auto& favorite : favorites) {
                auto it = index.find(favorite.url);
                if (it != index.end() && !locked.contains(it->second->groupTitle)) result.push_back(*it->second);
            }
            break;
        }
        case GroupKind::CATEGORY:
            for (const auto& channel : channels)
                if (channel.groupTitle == group.name) result.push_back(channel);
            break;
    }
    return result;
}

std::vector<ChannelGroup> liveGroups(const LiveM3u8ListResult& channels, const std::vector<std::string>& categories,
                                     const LiveM3u8ListResult& favorites, const IsCategoryLocked& isLocked) {
    std::map<std::string, size_t> counts;
    for (const auto& channel : channels) counts[channel.groupTitle]++;

    ChannelGroup all{GroupKind::ALL, "", 0};
    ChannelGroup favorite{GroupKind::FAVORITES, "", 0};
    favorite.count = channelsOfGroup(channels, favorite, favorites, isLocked).size();
    for (const auto& category : counts)
        if (!isLocked(category.first)) all.count += category.second;

    std::vector<ChannelGroup> groups = {all, favorite};
    for (const auto& category : categories) groups.push_back({GroupKind::CATEGORY, category, counts[category]});
    return groups;
}

const LiveM3u8* lastWatched(const LiveM3u8ListResult& history, const LiveM3u8ListResult& channels,
                            const std::function<bool(const LiveM3u8& channel)>& isHidden) {
    const auto index = indexByUrl(channels);
    for (const auto& watched : history) {
        auto it = index.find(watched.url);
        if (it != index.end() && !isHidden(*it->second)) return it->second;
    }
    return nullptr;
}

}  // namespace tsvitch
