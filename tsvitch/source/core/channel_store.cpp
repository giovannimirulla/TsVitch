#include "core/channel_store.hpp"

#include "utils/file_helper.hpp"

namespace tsvitch {

LiveM3u8ListResult loadChannelList(const std::string& path) {
    LiveM3u8ListResult channels;
    std::string data;
    if (!readFile(path, data)) return channels;
    auto json = nlohmann::json::parse(data, nullptr, false);
    if (!json.is_array()) return channels;
    for (const auto& entry : json) {
        try {
            auto channel = entry.get<LiveM3u8>();
            if (!channel.url.empty()) channels.push_back(std::move(channel));
        } catch (const std::exception&) {
            continue;  // skips a damaged entry and keeps the others
        }
    }
    return channels;
}

bool saveChannelList(const std::string& path, const LiveM3u8ListResult& channels) {
    // Titles come from playlists and may not be valid UTF-8
    return writeFileSafely(path, nlohmann::json(channels).dump(2, ' ', false, nlohmann::json::error_handler_t::replace));
}

}  // namespace tsvitch
