#include "api/playlist_client.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/logger.hpp>
#include <borealis/core/thread.hpp>
#include <chrono>
#include <cpr/cpr.h>
#include <memory>
#include <mutex>
#include <zlib.h>

#include "api/tsvitch/util/http.hpp"
#include "core/Catalog.hpp"
#include "core/channel_cache.hpp"
#include "utils/config_helper.hpp"
#include "utils/stream_helper.hpp"

using namespace brls::literals;

namespace tsvitch {

static constexpr long long PLAYLIST_CACHE_SECONDS = 15 * 60;
static constexpr long long GUIDE_REFRESH_SECONDS  = 3 * 3600;

// Providers refuse the guide (HTTP 429) when it is asked for too often
static constexpr long long XTREAM_EPG_CACHE_SECONDS = 5 * 60;
static constexpr long long XTREAM_EPG_PAUSE_SECONDS = 60;
static constexpr long HTTP_OK                       = 200;
static constexpr long HTTP_TOO_MANY_REQUESTS        = 429;

static long long now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

bool isXtreamMode() { return ProgramConfig::instance().getIntOption(SettingItem::IPTV_MODE) == 1; }

XtreamAccount currentXtreamAccount() {
    auto& config = ProgramConfig::instance();
    return {config.getXtreamServerUrl(), config.getXtreamUsername(), config.getXtreamPassword()};
}

static cpr::Response get(const std::string& url) {
    int timeout = std::max(15000, ProgramConfig::instance().getIntOption(SettingItem::M3U8_TIMEOUT));
    auto response =
        cpr::Get(cpr::Url{url}, cpr::ConnectTimeout{15000}, cpr::Timeout{timeout}, cpr::LowSpeed{1, 60},
                 HTTP::HEADERS, HTTP::PROXIES, CPR_SSL,
                 // Not {{"deflate", "gzip"}}, which C++ reads as one string between two unrelated pointers
                 cpr::AcceptEncoding{{cpr::AcceptEncodingMethods::deflate, cpr::AcceptEncodingMethods::gzip}});
    brls::Logger::info("GET {} -> {} ({} bytes)", redactUrl(url), response.status_code, response.text.size());
    if (response.error)
        brls::Logger::error("Error {}: {}", static_cast<int>(response.error.code), response.error.message);
    return response;
}

static std::string describe(const cpr::Response& response) {
    if (response.status_code == 401 || response.status_code == 403)
        return "tsvitch/setting/tools/test/iptv_auth_failed"_i18n;
    if (HTTP::isCertificateError(response)) return "tsvitch/setting/tools/test/tls_failed"_i18n;
    std::string message = "tsvitch/setting/tools/test/iptv_failed"_i18n;
    if (response.status_code) message += " (HTTP " + std::to_string(response.status_code) + ")";
    return message;
}

// Runs work on a background thread. An exception thrown there becomes an error message.
static void background(std::function<void()> work, FetchError error) {
    cpr::async([work = std::move(work), error = std::move(error)]() {
        try {
            work();
        } catch (const std::exception& e) {
            std::string message = e.what();
            brls::Logger::error("Playlist request failed: {}", message);
            brls::sync([error, message]() { error(message); });
        }
    });
}

static const char* xtreamAction(int contentType, bool categories) {
    static const char* actions[3][2] = {{"get_live_streams", "get_live_categories"},
                                        {"get_vod_streams", "get_vod_categories"},
                                        {"get_series", "get_series_categories"}};
    return actions[contentType == CONTENT_MOVIE ? 1 : contentType == CONTENT_SERIES ? 2 : 0][categories];
}

static void requireAccount(const XtreamAccount& account) {
    if (!account.isComplete()) throw std::runtime_error("tsvitch/xtream/account/missing"_i18n);
}

static Playlist downloadXtream(const XtreamAccount& account, int contentType) {
    requireAccount(account);
    auto categories = parseXtreamCategories(get(account.apiUrl(xtreamAction(contentType, true))).text);
    auto response   = get(account.apiUrl(xtreamAction(contentType, false)));
    if (response.status_code != 200) throw std::runtime_error(describe(response));

    Playlist playlist;
    if (!parseXtreamItems(response.text, contentType, account, categories, playlist.channels) &&
        playlist.channels.empty())
        throw std::runtime_error("tsvitch/setting/tools/test/iptv_parse_error"_i18n);
    return playlist;
}

static Playlist downloadM3u(const std::string& url) {
    auto response = get(url);
    if (response.status_code != 200) throw std::runtime_error(describe(response));
    Playlist playlist = parseM3u(response.text);
    if (playlist.channels.empty()) throw std::runtime_error("tsvitch/setting/tools/test/iptv_parse_error"_i18n);
    return playlist;
}

void fetchPlaylist(int contentType, bool forceRefresh, std::function<void(Playlist)> callback, FetchError error) {
    auto& config        = ProgramConfig::instance();
    const bool xtream   = isXtreamMode();
    const auto account  = currentXtreamAccount();
    const auto m3uUrl   = config.getM3U8Url();
    const int type      = xtream ? contentType : 0;
    const auto source   = xtream ? account.server + "\n" + account.username + "\n" + account.password : m3uUrl;
    const long long ttl = xtream ? config.getXtreamCacheTtlMinutes() * 60LL : PLAYLIST_CACHE_SECONDS;
    const auto file = config.getConfigDir() + (xtream ? "/xtream_" + std::to_string(type) + ".bin" : "/playlist.bin");

    background(
        [=]() {
            ChannelCache cache(file);
            Playlist playlist;
            long long age = 0;
            bool cached   = cache.load(source, now(), playlist, age);
            // ttl 0 means that the copy never expires
            if (!cached || forceRefresh || (ttl > 0 && (age > ttl || age < 0))) {
                try {
                    playlist = xtream ? downloadXtream(account, type) : downloadM3u(m3uUrl);
                    if (!playlist.channels.empty()) cache.save(source, playlist, now());
                } catch (const std::exception& e) {
                    // An old list is more useful than an error page
                    if (!cached) throw;
                    std::string message = e.what();
                    brls::sync([message]() { brls::Application::notify(message); });
                }
            }
            auto result = std::make_shared<Playlist>(std::move(playlist));
            brls::sync([callback, result, xtream, type]() {
                // Keep the Discover catalogue in step with the movie/series lists as they load
                if (xtream && (type == CONTENT_MOVIE || type == CONTENT_SERIES))
                    Catalog::instance().update(type,
                                               std::make_shared<const LiveM3u8ListResult>(result->channels));
                callback(std::move(*result));
            });
        },
        std::move(error));
}

void fetchCategories(int contentType, std::function<void(std::vector<std::string>)> callback, FetchError error) {
    const auto account = currentXtreamAccount();
    background(
        [=]() {
            requireAccount(account);
            auto response = get(account.apiUrl(xtreamAction(contentType, true)));
            if (response.status_code != 200) throw std::runtime_error(describe(response));
            std::vector<std::string> names;
            for (const auto& category : parseXtreamCategories(response.text)) names.push_back(category.second);
            brls::sync([callback, names]() { callback(names); });
        },
        std::move(error));
}

bool hasDetails(const LiveM3u8& item) {
    return isXtreamSeriesPlaceholder(item.url) || (isXtreamMode() && isXtreamMovie(item, currentXtreamAccount()));
}

void fetchMovie(const LiveM3u8& movie, std::function<void(VodDetails)> callback, FetchError error) {
    const auto account = currentXtreamAccount();
    background(
        [=]() {
            requireAccount(account);
            const auto response = get(account.apiUrl("get_vod_info&vod_id=" + urlEncode(movie.id)));
            VodDetails details;
            if (response.status_code != HTTP_OK || !parseXtreamMovie(response.text, details))
                throw std::runtime_error(describe(response));
            brls::sync([callback, details]() { callback(details); });
        },
        std::move(error));
}

void fetchSeries(const LiveM3u8& series, std::function<void(SeriesDetails)> callback, FetchError error) {
    const auto account = currentXtreamAccount();
    const auto season  = "tsvitch/xtream/series/season"_i18n;
    background(
        [=]() {
            requireAccount(account);
            auto response = get(account.apiUrl("get_series_info&series_id=" + urlEncode(series.id)));
            SeriesDetails details;
            if (response.status_code != HTTP_OK || !parseXtreamSeries(response.text, account, series, season, details))
                throw std::runtime_error("tsvitch/xtream/series/load_error"_i18n);
            brls::sync([callback, details]() { callback(details); });
        },
        std::move(error));
}

void testSource(std::function<void(bool, const std::string&)> callback) {
    const bool xtream  = isXtreamMode();
    const auto account = currentXtreamAccount();
    const auto url     = ProgramConfig::instance().getM3U8Url();
    background(
        [=]() {
            std::string message = "tsvitch/setting/tools/test/iptv_success"_i18n;
            if (xtream) {
                requireAccount(account);
                auto response = get(account.apiUrl(""));
                if (response.status_code != 200) throw std::runtime_error(describe(response));
                auto data = nlohmann::json::parse(response.text, nullptr, false);
                if (!data.is_object() || !data.contains("user_info") || !data["user_info"].is_object())
                    throw std::runtime_error("tsvitch/setting/tools/test/iptv_parse_error"_i18n);
                const auto auth = data["user_info"].value("auth", nlohmann::json());
                if (auth != 1 && auth != "1" && auth != true)
                    throw std::runtime_error("tsvitch/setting/tools/test/iptv_auth_failed"_i18n);
            } else {
                message += " (" + std::to_string(downloadM3u(url).channels.size()) + ")";
            }
            brls::sync([callback, message]() { callback(true, message); });
        },
        [callback](const std::string& message) { callback(false, message); });
}

void testProxy(std::function<void(bool, const std::string&)> callback) {
    background(
        [callback]() {
            // The host that the app needs anyway to look for updates
            auto response       = get("https://api.github.com/zen");
            bool ok             = response.status_code == 200;
            std::string message = ok                     ? "tsvitch/setting/tools/test/success"_i18n
                                  : response.error.message.empty()
                                      ? "HTTP " + std::to_string(response.status_code)
                                      : response.error.message;
            brls::sync([callback, ok, message]() { callback(ok, message); });
        },
        [callback](const std::string& message) { callback(false, message); });
}

// ----- TV guide -----

namespace {

struct Guide {
    std::string url;
    std::unordered_set<std::string> channels;
    std::map<std::string, std::vector<Programme>> programmes;
    long long loadedAt = 0;
    bool loading       = false;
    std::function<void()> pending;  // answer for the last channel opened while loading
};

// Guide of a single Xtream channel
struct XtreamEpg {
    std::vector<Programme> programmes;
    long long loadedAt = 0;
    std::vector<ProgrammesCallback> pending;  // not empty while a request is running
};

}  // namespace

// Only used on the UI thread; a new playlist replaces the object, which orphans pending downloads
static std::shared_ptr<Guide> guide = std::make_shared<Guide>();

// Only used on the UI thread. The key is the stream url, that tells the account too.
static std::map<std::string, XtreamEpg> xtreamEpgs;
static long long xtreamEpgPausedUntil = 0;

void setGuide(const Playlist& playlist) {
    if (playlist.epgUrl == guide->url && !guide->url.empty()) return;
    // A new playlist (or a different Xtream account) invalidates the per-channel EPG cache,
    // which is keyed by stream url; also keeps it from growing for a whole session.
    xtreamEpgs.clear();
    xtreamEpgPausedUntil = 0;
    guide      = std::make_shared<Guide>();
    guide->url = playlist.epgUrl;
    if (guide->url.empty()) return;
    for (const auto& channel : playlist.channels)
        if (!channel.id.empty()) guide->channels.insert(channel.id);
}

static std::map<std::string, std::vector<Programme>> downloadGuide(const std::string& url,
                                                                   const std::unordered_set<std::string>& channels) {
    XmltvReader reader(channels, now() - 3600, now() + 12 * 3600);
    z_stream stream{};
    bool first = true, compressed = false, done = false;
    std::vector<char> plain(64 * 1024);

    cpr::Session session;
    session.SetUrl(cpr::Url{url});
    session.SetConnectTimeout(cpr::ConnectTimeout{15000});
    session.SetLowSpeed(cpr::LowSpeed{1, 60});
    session.SetHeader(HTTP::HEADERS);
    session.SetProxies(HTTP::PROXIES);
    session.SetOption(CPR_SSL);
    auto response = session.Download(cpr::WriteCallback([&](const std::string_view& data, intptr_t) {
        if (first) {
            first      = false;
            compressed = data.size() > 1 && data[0] == '\x1f' && data[1] == '\x8b';
            if (compressed && inflateInit2(&stream, 15 + 32) != Z_OK) return false;
        }
        if (!compressed) {
            reader.feed(data);
            return true;
        }
        stream.next_in  = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
        stream.avail_in = static_cast<uInt>(data.size());
        while (!done) {
            stream.next_out  = reinterpret_cast<Bytef*>(plain.data());
            stream.avail_out = static_cast<uInt>(plain.size());
            int result       = inflate(&stream, Z_NO_FLUSH);
            if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR) return false;
            reader.feed({plain.data(), plain.size() - stream.avail_out});
            done = result == Z_STREAM_END;
            if (stream.avail_out > 0) break;
        }
        return true;
    }));
    if (compressed) inflateEnd(&stream);
    brls::Logger::info("TV guide {} -> {} ({} channels)", redactUrl(url), response.status_code,
                       reader.programmes.size());
    return std::move(reader.programmes);
}

static void fetchGuideProgrammes(const std::string& id, ProgrammesCallback callback) {
    auto current = guide;
    if (id.empty() || current->url.empty() || !current->channels.count(id)) return;

    auto answer = [current, id, callback]() {
        auto it = current->programmes.find(id);
        if (it != current->programmes.end()) callback(it->second);
    };
    if (current->loadedAt && now() - current->loadedAt < GUIDE_REFRESH_SECONDS) {
        answer();
        return;
    }
    current->pending = answer;
    if (current->loading) return;
    current->loading = true;
    background(
        [current]() {
            auto programmes =
                std::make_shared<std::map<std::string, std::vector<Programme>>>(downloadGuide(current->url, current->channels));
            brls::sync([current, programmes]() {
                current->programmes = std::move(*programmes);
                current->loadedAt   = now();
                current->loading    = false;
                auto pending        = std::move(current->pending);
                current->pending    = nullptr;
                pending();
            });
        },
        [current](const std::string&) {
            current->loading = false;
            current->pending = nullptr;
        });
}

static void failXtreamEpg(const std::string& url) { xtreamEpgs[url].pending.clear(); }

static void storeXtreamEpg(const std::string& url, std::vector<Programme> programmes) {
    auto& epg      = xtreamEpgs[url];
    epg.programmes = std::move(programmes);
    epg.loadedAt   = now();
    auto pending   = std::move(epg.pending);
    epg.pending.clear();
    if (epg.programmes.empty()) return;
    // A copy: a callback may ask for another channel
    const auto result = epg.programmes;
    for (const auto& callback : pending) callback(result);
}

static void fetchXtreamEpg(const XtreamAccount& account, const LiveM3u8& channel, ProgrammesCallback callback) {
    auto& epg        = xtreamEpgs[channel.url];
    const bool fresh = epg.loadedAt && now() - epg.loadedAt < XTREAM_EPG_CACHE_SECONDS;
    if (fresh || now() < xtreamEpgPausedUntil) {
        const auto programmes = epg.programmes;
        if (!programmes.empty()) callback(programmes);
        return;
    }
    epg.pending.push_back(std::move(callback));
    if (epg.pending.size() > 1) return;  // already being requested

    const std::string url     = channel.url;
    // Not get_short_epg: some providers answer it with the next few hours only, whatever the limit is
    const std::string request = account.apiUrl("get_simple_data_table&stream_id=" + urlEncode(channel.id));
    background(
        [url, request]() {
            const auto response = get(request);
            if (response.status_code == HTTP_OK) {
                auto programmes = parseXtreamEpg(response.text);
                brls::sync([url, programmes]() { storeXtreamEpg(url, programmes); });
                return;
            }
            const bool tooMany = response.status_code == HTTP_TOO_MANY_REQUESTS;
            brls::sync([url, tooMany]() {
                if (tooMany) xtreamEpgPausedUntil = now() + XTREAM_EPG_PAUSE_SECONDS;
                failXtreamEpg(url);
            });
        },
        [url](const std::string&) { failXtreamEpg(url); });
}

void fetchProgrammes(const LiveM3u8& channel, ProgrammesCallback callback) {
    if (channel.type != CONTENT_LIVE) return;
    if (!isXtreamMode()) {
        fetchGuideProgrammes(channel.id, std::move(callback));
        return;
    }
    // Favorites may come from another source: ask only for channels of this account
    const auto account = currentXtreamAccount();
    if (!account.isComplete() || channel.url != account.streamUrl("live", channel.id, "ts")) return;
    fetchXtreamEpg(account, channel, std::move(callback));
}

void fetchNowNext(const LiveM3u8& channel, std::function<void(NowNext)> callback) {
    fetchProgrammes(channel, [callback](const std::vector<Programme>& programmes) {
        callback(findNowNext(programmes, now()));
    });
}

}  // namespace tsvitch
