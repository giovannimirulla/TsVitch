#include "core/playlist_parser.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string_view>

namespace tsvitch {

static std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}

static bool endsWith(const std::string& text, const char* suffix) {
    size_t n = std::strlen(suffix);
    return text.size() >= n && text.compare(text.size() - n, n, suffix) == 0;
}

std::string sanitizeText(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    bool space = false;
    for (unsigned char c : text) {
        if (c == ' ' || (c >= 9 && c <= 13)) {
            space = !out.empty();
        } else if (c >= 32 && c != 127) {
            if (space) out += ' ';
            space = false;
            out += static_cast<char>(c);
        }
    }
    return out;
}

std::string trim(const std::string& text) {
    static const char* whitespace = " \t\r\n\v\f";
    const size_t start            = text.find_first_not_of(whitespace);
    if (start == std::string::npos) return "";
    return text.substr(start, text.find_last_not_of(whitespace) - start + 1);
}

std::string urlEncode(const std::string& text) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

std::string redactUrl(const std::string& url) {
    size_t hostStart = url.find("://");
    if (hostStart == std::string::npos) return url.empty() ? "" : "***";
    hostStart += 3;
    size_t hostEnd = url.find_first_of("/?#", hostStart);
    if (hostEnd == std::string::npos) hostEnd = url.size();
    std::string host = url.substr(hostStart, hostEnd - hostStart);
    size_t at        = host.rfind('@');
    if (at != std::string::npos) host = "***" + host.substr(at);
    // Paths and queries of IPTV links commonly embed the account, so only the host is kept
    return url.substr(0, hostStart) + host + (hostEnd < url.size() ? "/***" : "");
}

static std::string trimSlash(std::string server) {
    while (!server.empty() && server.back() == '/') server.pop_back();
    return server;
}

std::string XtreamAccount::apiUrl(const std::string& action) const {
    return trimSlash(server) + "/player_api.php?username=" + urlEncode(username) + "&password=" + urlEncode(password) +
           (action.empty() ? "" : "&action=" + action);
}

std::string XtreamAccount::streamUrl(const std::string& kind, const std::string& id,
                                     const std::string& extension) const {
    return trimSlash(server) + "/" + kind + "/" + urlEncode(username) + "/" + urlEncode(password) + "/" + id + "." +
           extension;
}

// Reads key="value" pairs from the attribute section of a line; returns the offset right after them,
// which for #EXTINF is the comma that introduces the title.
static size_t readAttributes(std::string_view line, size_t pos, std::map<std::string, std::string>& attributes) {
    while (pos < line.size() && line[pos] != ',') {
        size_t equals = pos;
        while (equals < line.size() && line[equals] != '=' && line[equals] != ',' && !std::isspace((unsigned char)line[equals]))
            ++equals;
        if (equals + 1 >= line.size() || line[equals] != '=') {
            pos = equals < line.size() && line[equals] == ',' ? equals : equals + 1;
            continue;
        }
        std::string key = toLower(std::string(line.substr(pos, equals - pos)));
        size_t start    = equals + 1;
        size_t end;
        if (line[start] == '"') {
            ++start;
            end = line.find('"', start);
            if (end == std::string_view::npos) return line.find(',', start);  // unbalanced quote
            pos = end + 1;
        } else {
            end = start;
            while (end < line.size() && line[end] != ',' && !std::isspace((unsigned char)line[end])) ++end;
            pos = end;
        }
        attributes[key] = std::string(line.substr(start, end - start));
    }
    return pos;
}

static int guessContentType(const std::string& url) {
    std::string path = toLower(url.substr(0, url.find_first_of("?#")));
    if (path.find("/series/") != std::string::npos) return CONTENT_SERIES;
    if (path.find("/movie/") != std::string::npos) return CONTENT_MOVIE;
    for (const char* extension : {".mp4", ".mkv", ".avi", ".mov", ".webm", ".m4v"})
        if (endsWith(path, extension)) return CONTENT_MOVIE;
    return CONTENT_LIVE;
}

Playlist parseM3u(const std::string& content) {
    Playlist playlist;
    playlist.channels.reserve(std::count(content.begin(), content.end(), '\n') / 2);

    LiveM3u8 current;
    bool hasInfo = false;
    std::string stickyGroup;  // #EXTGRP applies to the following entries as well

    std::string_view text(content);
    if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);

    while (!text.empty()) {
        size_t eol            = text.find('\n');
        std::string_view line = text.substr(0, eol);
        text.remove_prefix(eol == std::string_view::npos ? text.size() : eol + 1);
        while (!line.empty() && std::isspace((unsigned char)line.back())) line.remove_suffix(1);
        while (!line.empty() && std::isspace((unsigned char)line.front())) line.remove_prefix(1);
        if (line.empty()) continue;

        if (line.substr(0, 7) == "#EXTM3U") {
            std::map<std::string, std::string> attributes;
            // The header has no title, so a comma only separates several guide URLs
            readAttributes(line, 7, attributes);
            std::string epg = attributes.count("x-tvg-url") ? attributes["x-tvg-url"] : attributes["url-tvg"];
            epg             = epg.substr(0, epg.find(','));
            if (epg.find("://") != std::string::npos) playlist.epgUrl = epg;
        } else if (line.substr(0, 8) == "#EXTINF:") {
            std::map<std::string, std::string> attributes;
            size_t comma       = readAttributes(line, 8, attributes);
            current            = LiveM3u8();
            current.id         = attributes["tvg-id"];
            current.chno       = attributes["tvg-chno"];
            current.logo       = attributes["tvg-logo"];
            current.groupTitle = attributes["group-title"];
            if (comma < line.size()) current.title = sanitizeText(std::string(line.substr(comma + 1)));
            if (current.title.empty()) current.title = sanitizeText(attributes["tvg-name"]);
            hasInfo = true;
        } else if (line.substr(0, 8) == "#EXTGRP:") {
            stickyGroup = std::string(line.substr(8));
        } else if (line.front() != '#' && hasInfo) {
            current.url = std::string(line);
            if (current.title.empty()) current.title = current.id.empty() ? redactUrl(current.url) : current.id;
            if (current.groupTitle.empty()) current.groupTitle = stickyGroup;
            std::replace(current.groupTitle.begin(), current.groupTitle.end(), ';', ' ');
            current.groupTitle = sanitizeText(current.groupTitle);
            current.type       = guessContentType(current.url);
            playlist.channels.push_back(std::move(current));
            current = LiveM3u8();
            hasInfo = false;
        }
    }
    return playlist;
}

std::map<std::string, std::string> parseXtreamCategories(const std::string& body) {
    std::map<std::string, std::string> categories;
    auto data = nlohmann::json::parse(body, nullptr, false);
    if (!data.is_array()) return categories;
    for (const auto& item : data) {
        if (!item.is_object() || !item.contains("category_id") || !item.contains("category_name")) continue;
        const auto& id   = item["category_id"];
        const auto& name = item["category_name"];
        if (!name.is_string() || id.is_null()) continue;
        categories[id.is_string() ? id.get<std::string>() : id.dump()] = sanitizeText(name.get<std::string>());
    }
    return categories;
}

namespace {

// Collects the scalar fields of every object found directly inside the root array (or root object:
// some panels number the items instead of returning a list).
class ItemReader : public nlohmann::json_sax<nlohmann::json> {
public:
    explicit ItemReader(std::function<void(std::map<std::string, std::string>&)> onItem) : onItem(std::move(onItem)) {}

    bool null() override { return true; }
    bool boolean(bool) override { return true; }
    bool number_integer(number_integer_t value) override { return store(std::to_string(value)); }
    bool number_unsigned(number_unsigned_t value) override { return store(std::to_string(value)); }
    bool number_float(number_float_t, const string_t& text) override { return store(text); }
    bool string(string_t& value) override { return store(value); }
    bool binary(binary_t&) override { return true; }
    bool key(string_t& value) override {
        if (depth == 2) currentKey = value;
        return true;
    }
    bool start_object(std::size_t) override {
        if (++depth == 2) fields.clear();
        return true;
    }
    bool end_object() override {
        if (depth-- == 2) onItem(fields);
        return true;
    }
    bool start_array(std::size_t) override {
        ++depth;
        return true;
    }
    bool end_array() override {
        --depth;
        return true;
    }
    bool parse_error(std::size_t, const std::string&, const nlohmann::detail::exception&) override { return false; }

private:
    bool store(const std::string& value) {
        if (depth != 2) return true;
        for (const char* wanted : {"stream_id", "series_id", "id", "num", "name", "stream_icon", "cover", "category_id",
                                   "category_name", "container_extension"})
            if (currentKey == wanted) {
                fields[currentKey] = value;
                break;
            }
        return true;
    }

    std::function<void(std::map<std::string, std::string>&)> onItem;
    std::map<std::string, std::string> fields;
    std::string currentKey;
    int depth = 0;
};

}  // namespace

bool parseXtreamItems(const std::string& body, int contentType, const XtreamAccount& account,
                      const std::map<std::string, std::string>& categories, LiveM3u8ListResult& out) {
    const bool series = contentType == CONTENT_SERIES;
    ItemReader reader([&](std::map<std::string, std::string>& fields) {
        LiveM3u8 item;
        item.id = fields[series ? "series_id" : "stream_id"];
        if (item.id.empty()) item.id = fields["id"];
        item.title = sanitizeText(fields["name"]);
        if (item.id.empty() || item.title.empty()) return;

        item.chno     = fields["num"];
        item.logo     = fields[series ? "cover" : "stream_icon"];
        item.type     = contentType;
        auto category = categories.find(fields["category_id"]);
        item.groupTitle = category != categories.end() ? category->second : sanitizeText(fields["category_name"]);

        if (series) {
            item.url = "xtream-series://" + item.id;
        } else if (contentType == CONTENT_MOVIE) {
            const std::string& extension = fields["container_extension"];
            item.url                     = account.streamUrl("movie", item.id, extension.empty() ? "mp4" : extension);
        } else {
            item.url = account.streamUrl("live", item.id, "ts");
        }
        out.push_back(std::move(item));
    });
    return nlohmann::json::sax_parse(body, &reader);
}

// Panels are not consistent about sending numbers as numbers or strings
static std::string scalar(const nlohmann::json& object, const char* key) {
    if (!object.is_object() || !object.contains(key)) return "";
    const auto& value = object[key];
    if (value.is_string()) return value.get<std::string>();
    return value.is_number() ? value.dump() : "";
}

bool parseXtreamEpisodes(const std::string& body, const XtreamAccount& account, const LiveM3u8& series,
                         const std::string& seasonWord, SeasonList& out) {
    auto data = nlohmann::json::parse(body, nullptr, false);
    if (!data.is_object()) return false;
    if (!data.contains("episodes")) return true;

    std::string cover = data.contains("info") ? scalar(data["info"], "cover") : "";
    if (cover.empty()) cover = series.logo;

    // Either {"1": [episodes], ...} or [[episodes], ...]
    std::map<int, LiveM3u8ListResult> seasons;
    int position = 0;
    for (const auto& entry : data["episodes"].items()) {
        ++position;
        if (!entry.value().is_array()) continue;
        for (const auto& episode : entry.value()) {
            LiveM3u8 item;
            item.id = scalar(episode, "id");
            if (item.id.empty()) continue;
            std::string season = scalar(episode, "season");
            if (season.empty()) season = data["episodes"].is_object() ? entry.key() : std::to_string(position);
            const int number = std::atoi(season.c_str());

            item.chno       = scalar(episode, "episode_num");
            item.groupTitle = seasonWord + " " + std::to_string(number);
            item.title      = sanitizeText(scalar(episode, "title"));
            if (item.title.empty()) item.title = item.groupTitle + " - " + item.chno;
            item.logo = cover;
            item.type = CONTENT_SERIES;
            item.url  = scalar(episode, "direct_source");
            if (item.url.find("://") == std::string::npos) {
                std::string extension = scalar(episode, "container_extension");
                item.url              = account.streamUrl("series", item.id, extension.empty() ? "mkv" : extension);
            }
            seasons[number].push_back(std::move(item));
        }
    }
    for (auto& season : seasons) {
        const std::string label = season.second.front().groupTitle;
        out.emplace_back(label, std::move(season.second));
    }
    return true;
}

}  // namespace tsvitch
