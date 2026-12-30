#include "core/Catalog.hpp"

#include <chrono>

#include <borealis/core/logger.hpp>
#include <borealis/core/thread.hpp>

#include "api/playlist_client.hpp"
#include "core/playlist_parser.hpp"
#include "utils/config_helper.hpp"

namespace {

/// A series name as the title index keeps it: without separators around it, ASCII letters in lower case
std::string titleKey(const std::string& title) {
    static const char* separators = " -:|.\t";
    size_t start = title.find_first_not_of(separators);
    if (start == std::string::npos) return "";
    std::string key = title.substr(start, title.find_last_not_of(separators) - start + 1);
    for (auto& c : key)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return key;
}

/// Where the season and episode code (S01E03) of an episode's name starts, npos without one
size_t seasonCode(const std::string& title) {
    auto digit = [&title](size_t i) { return i < title.size() && title[i] >= '0' && title[i] <= '9'; };
    auto apart = [](char c) { return c == ' ' || c == '-' || c == '|' || c == ':' || c == '.'; };
    for (size_t i = 1; i < title.size(); i++) {
        if ((title[i] != 'S' && title[i] != 's') || !digit(i + 1) || !apart(title[i - 1])) continue;
        size_t j = i + 1;
        while (digit(j)) j++;
        if (j < title.size() && (title[j] == 'E' || title[j] == 'e') && digit(j + 1)) return i;
    }
    return std::string::npos;
}

bool xtreamMode() { return ProgramConfig::instance().getIntOption(SettingItem::IPTV_MODE) == 1; }

}  // namespace

Catalog& Catalog::instance() {
    // Never destroyed: background work may still finish while the app closes
    static auto* catalog = new Catalog();
    return *catalog;
}

std::shared_ptr<Catalog::Part> Catalog::build(const tsvitch::LiveM3u8ListResult& list, uint64_t seq) {
    auto part = std::make_shared<Part>();
    part->seq = seq;
    part->items.reserve(list.size() / 2);
    // The adult check looks at category names: once per category, not once per item
    std::unordered_map<std::string, bool> adultCategory;
    for (const auto& item : list) {
        if (item.id.empty()) continue;
        auto known = adultCategory.find(item.groupTitle);
        if (known == adultCategory.end())
            known = adultCategory
                        .emplace(item.groupTitle, ProgramConfig::instance().isAdultCategory(item.groupTitle))
                        .first;
        if (known->second) continue;
        auto index = static_cast<uint32_t>(part->items.size());
        if (item.tmdb > 0) {
            auto found = part->byTmdb.find(item.tmdb);
            if (found != part->byTmdb.end()) {
                // The same title again (another category, language or quality): the first one stays
                index       = found->second;
                auto& count = part->versions[item.tmdb];
                count       = count == 0 ? 2 : count + 1;
            } else {
                part->byTmdb.emplace(item.tmdb, index);
            }
        }
        part->byId.emplace(item.id, index);
        if (item.type == 2) {
            auto key = titleKey(item.title);
            if (!key.empty()) part->byTitle.emplace(std::move(key), index);
        }
        if (index == part->items.size()) part->items.push_back(item);
    }
    part->items.shrink_to_fit();
    // No TMDB ids at all: the provider's list does not carry them, so Discover has nothing to show
    part->upgrade = !part->items.empty() && part->byTmdb.empty();
    return part;
}

void Catalog::apply(int contentType, std::shared_ptr<Part> built) {
    auto& slot = contentType == 2 ? series : movies;
    // A list read from the cache before a download finished must not replace the downloaded one
    if (slot && slot->seq > built->seq) return;
    slot = std::move(built);
    gen++;
    if (movies && series) {
        loaded  = true;
        loading = false;
    }
    changed.fire();
}

void Catalog::ensureLoaded() {
    if (loaded || loading || !xtreamMode()) return;
    loading = true;
    // Load whichever part is missing through TsVitch's cached playlist loader; the fetchPlaylist hook feeds
    // update() with the result (no network when the cache is still fresh).
    bool need[2] = {movies == nullptr, series == nullptr};
    for (int type = 1; type <= 2; type++) {
        if (!need[type - 1]) continue;
        tsvitch::fetchPlaylist(
            type, false, [](tsvitch::Playlist) {}, [](const std::string&) {});
    }
}

void Catalog::update(int contentType, std::shared_ptr<const tsvitch::LiveM3u8ListResult> list) {
    if ((contentType != 1 && contentType != 2) || !list) return;
    auto seq = ++nextSeq;
    brls::Threading::async([this, contentType, list, seq]() {
        auto built = build(*list, seq);
        brls::sync([this, contentType, built]() { this->apply(contentType, built); });
    });
}

void Catalog::reset() {
    // Work already started for the old lists is dropped by its older number
    nextSeq += 1000;
    movies  = nullptr;
    series  = nullptr;
    loaded  = false;
    loading = false;
    gen++;
    changed.fire();
}

const Catalog::Part* Catalog::part(int contentType) const {
    return contentType == 2 ? series.get() : contentType == 1 ? movies.get() : nullptr;
}

const std::vector<tsvitch::LiveM3u8>& Catalog::items(int contentType) const {
    static const std::vector<tsvitch::LiveM3u8> empty;
    const Part* p = part(contentType);
    return p ? p->items : empty;
}

const tsvitch::LiveM3u8* Catalog::find(int contentType, int tmdb) const {
    const Part* p = part(contentType);
    if (!p || tmdb <= 0) return nullptr;
    auto it = p->byTmdb.find(tmdb);
    return it != p->byTmdb.end() ? &p->items[it->second] : nullptr;
}

const tsvitch::LiveM3u8* Catalog::findById(int contentType, const std::string& id) const {
    const Part* p = part(contentType);
    if (!p || id.empty()) return nullptr;
    auto it = p->byId.find(id);
    return it != p->byId.end() ? &p->items[it->second] : nullptr;
}

int Catalog::tmdbOf(const tsvitch::LiveM3u8& item, int& type) const {
    static const std::string seriesScheme = "xtream-series://";
    if (item.type == 1) {
        type = 1;
        if (item.tmdb > 0) return item.tmdb;
        const auto* found = findById(1, item.id);
        return found ? found->tmdb : 0;
    }
    if (item.type != 2) return 0;
    type = 2;
    if (item.url.rfind(seriesScheme, 0) == 0) {
        if (item.tmdb > 0) return item.tmdb;
        const auto* found = findById(2, item.id);
        return found ? found->tmdb : 0;
    }
    // An episode: its series
    const auto* s = seriesOf(item);
    return s ? s->tmdb : 0;
}

const tsvitch::LiveM3u8* Catalog::seriesOf(const tsvitch::LiveM3u8& episode) const {
    if (!episode.seriesId.empty()) return findById(2, episode.seriesId);
    // Fallback: most providers start the name of an episode with the name of its series
    const Part* p = part(2);
    size_t code   = seasonCode(episode.title);
    if (!p || code == std::string::npos) return nullptr;
    auto it = p->byTitle.find(titleKey(episode.title.substr(0, code)));
    return it != p->byTitle.end() ? &p->items[it->second] : nullptr;
}

int Catalog::versions(int contentType, int tmdb) const {
    const Part* p = part(contentType);
    if (!p) return 0;
    auto it = p->versions.find(tmdb);
    return it != p->versions.end() ? it->second : (p->byTmdb.count(tmdb) ? 1 : 0);
}

bool Catalog::needsUpgrade(int contentType) const {
    const Part* p = part(contentType);
    return p && p->upgrade;
}
