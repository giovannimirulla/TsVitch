#include "core/FavoriteManager.hpp"

#include <algorithm>

#include "core/channel_store.hpp"
#include "utils/config_helper.hpp"

FavoriteManager::FavoriteManager(std::string path) : file(std::move(path)), channels(tsvitch::loadChannelList(file)) {
    for (const auto& channel : channels) urls.insert(channel.url);
}

FavoriteManager* FavoriteManager::get() {
    static FavoriteManager instance(ProgramConfig::instance().getConfigDir() + "/favorites.json");
    return &instance;
}

void FavoriteManager::toggle(const tsvitch::LiveM3u8& channel) {
    if (channel.url.empty()) return;
    if (urls.erase(channel.url)) {
        const std::string url = channel.url;  // channel may be an element of the list
        channels.erase(std::remove_if(channels.begin(), channels.end(),
                                      [&url](const tsvitch::LiveM3u8& c) { return c.url == url; }),
                       channels.end());
    } else {
        urls.insert(channel.url);
        channels.push_back(channel);
    }
    tsvitch::saveChannelList(file, channels);
    GA("toggle_favorite");
}
