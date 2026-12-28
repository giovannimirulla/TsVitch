#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "api/tsvitch/result/home_live_result.h"

// Playlist parsing without any UI or network dependency, so it can be unit tested (see tests/).
namespace tsvitch {

struct Playlist {
    LiveM3u8ListResult channels;
    std::string epgUrl;  // XMLTV guide announced by the playlist, if any
};

struct XtreamAccount {
    std::string server;
    std::string username;
    std::string password;

    bool isComplete() const { return !server.empty() && !username.empty() && !password.empty(); }

    // player_api.php URL with URL-encoded credentials
    std::string apiUrl(const std::string& action) const;
    // Playable URL: kind is "live", "movie" or "series"
    std::string streamUrl(const std::string& kind, const std::string& id, const std::string& extension) const;
};

// Content types, as stored in LiveM3u8::type
enum ContentType { CONTENT_LIVE = 0, CONTENT_MOVIE = 1, CONTENT_SERIES = 2 };

// Collapses whitespace, drops control characters and trims
std::string sanitizeText(const std::string& text);

// Removes the whitespace and line breaks at both ends, and keeps the inner ones
std::string trim(const std::string& text);

std::string urlEncode(const std::string& text);

// Hides credentials in a URL (query, path and userinfo) so that it can be logged
std::string redactUrl(const std::string& url);

Playlist parseM3u(const std::string& content);

// category_id -> category_name. Returns an empty map on malformed input.
std::map<std::string, std::string> parseXtreamCategories(const std::string& body);

// Parses get_live_streams / get_vod_streams / get_series. Items are read one by one without building
// a JSON tree, so that very large catalogues fit in the Switch memory. Returns false on malformed input.
bool parseXtreamItems(const std::string& body, int contentType, const XtreamAccount& account,
                      const std::map<std::string, std::string>& categories, LiveM3u8ListResult& out);

// Episodes grouped by season, in broadcast order: (season label, episodes)
typedef std::vector<std::pair<std::string, LiveM3u8ListResult>> SeasonList;

// What is known about a movie or a series, ready to be shown. Every field may be empty.
struct VodDetails {
    std::string cover;
    std::string year;
    std::string genre;
    std::string duration;
    std::string rating;
    std::string plot;
    std::string director;
    std::string cast;
};

struct SeriesDetails {
    VodDetails about;
    SeasonList seasons;
    std::map<std::string, std::string> durations;  // of the episodes that have one, by id
};

// Whether the url is the one that the account gives to this movie: only then the server can tell more about it
bool isXtreamMovie(const LiveM3u8& item, const XtreamAccount& account);

// Parses get_vod_info. Returns false on malformed input.
bool parseXtreamMovie(const std::string& body, VodDetails& out);

// Parses get_series_info. seasonWord is the localized "Season" used for the labels.
// Returns false on malformed input.
bool parseXtreamSeries(const std::string& body, const XtreamAccount& account, const LiveM3u8& series,
                       const std::string& seasonWord, SeriesDetails& out);

}  // namespace tsvitch
