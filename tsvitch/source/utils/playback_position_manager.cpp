#include "utils/playback_position_manager.hpp"

#include <chrono>
#include <nlohmann/json.hpp>

#include "utils/config_helper.hpp"
#include "utils/file_helper.hpp"

namespace tsvitch::PlaybackPositionManager {

static std::string getPath() { return ProgramConfig::instance().getConfigDir() + "/playback_positions.json"; }

static int64_t now() { return std::chrono::system_clock::now().time_since_epoch().count(); }

// Drops damaged entries and those older than 30 days
static nlohmann::json load() {
    using namespace std::chrono;
    static const int64_t MAX_AGE = duration_cast<system_clock::duration>(hours(24 * 30)).count();

    std::string text;
    readFile(getPath(), text);
    auto stored            = nlohmann::json::parse(text, nullptr, false);
    nlohmann::json entries = nlohmann::json::object();
    if (!stored.is_object()) return entries;
    for (const auto& [url, entry] : stored.items()) {
        if (!entry.is_object() || !entry.contains("position") || !entry["position"].is_number() ||
            !entry.contains("timestamp") || !entry["timestamp"].is_number())
            continue;
        if (now() - entry["timestamp"].get<int64_t>() <= MAX_AGE) entries[url] = entry;
    }
    return entries;
}

void savePosition(const std::string& url, int64_t position, int64_t duration) {
    if (url.empty() || duration <= 0) return;
    auto entries = load();
    if (position < 5 || duration - position < 30) {
        if (!entries.erase(url)) return;
    } else {
        entries[url] = {{"position", position}, {"duration", duration}, {"timestamp", now()}};
    }
    writeFileSafely(getPath(), entries.dump(2, ' ', false, nlohmann::json::error_handler_t::replace));
}

int64_t getPosition(const std::string& url) {
    auto entries = load();
    return entries.contains(url) ? entries[url]["position"].get<int64_t>() : 0;
}

bool getProgress(const std::string& url, int64_t& position, int64_t& duration) {
    auto entries = load();
    if (!entries.contains(url)) return false;
    const auto& entry = entries[url];
    position          = entry.value("position", int64_t{0});
    duration          = entry.value("duration", int64_t{0});
    return duration > 0;
}

void clearPosition(const std::string& url) {
    if (url.empty()) return;
    auto entries = load();
    if (!entries.erase(url)) return;
    writeFileSafely(getPath(), entries.dump(2, ' ', false, nlohmann::json::error_handler_t::replace));
}

}  // namespace tsvitch::PlaybackPositionManager
