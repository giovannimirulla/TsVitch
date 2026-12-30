#include "core/HistoryManager.hpp"

#include <algorithm>

#include "core/channel_store.hpp"
#include "utils/config_helper.hpp"

HistoryManager::HistoryManager(std::string path) : file(std::move(path)), channels(tsvitch::loadChannelList(file)) {}

HistoryManager* HistoryManager::get() {
    static HistoryManager instance(ProgramConfig::instance().getConfigDir() + "/history.json");
    return &instance;
}

void HistoryManager::add(const tsvitch::LiveM3u8& channel) {
    const tsvitch::LiveM3u8 added = channel;  // channel may be an element of the list
    channels.erase(std::remove_if(channels.begin(), channels.end(),
                                  [&added](const tsvitch::LiveM3u8& c) { return c.url == added.url; }),
                   channels.end());
    channels.insert(channels.begin(), added);
    if (channels.size() > MAX_ITEMS) channels.resize(MAX_ITEMS);
    tsvitch::saveChannelList(file, channels);
}

void HistoryManager::remove(const std::string& url) {
    channels.erase(std::remove_if(channels.begin(), channels.end(),
                                  [&url](const tsvitch::LiveM3u8& c) { return c.url == url; }),
                   channels.end());
    tsvitch::saveChannelList(file, channels);
}

void HistoryManager::clearByType(int type) {
    channels.erase(std::remove_if(channels.begin(), channels.end(),
                                  [type](const tsvitch::LiveM3u8& c) { return c.type == type; }),
                   channels.end());
    tsvitch::saveChannelList(file, channels);
}

void HistoryManager::clearAll() {
    channels.clear();
    tsvitch::saveChannelList(file, channels);
}
