#include "api/tmdb.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>
#include <borealis/core/application.hpp>
#include <borealis/core/logger.hpp>
#include <borealis/core/thread.hpp>

#include "api/tsvitch/util/http.hpp"
#include "utils/config_helper.hpp"

#ifndef TMDB_API_KEY
#define TMDB_API_KEY ""
#endif

namespace tsvitch {

namespace {

constexpr int WORKERS      = 5;
constexpr int GAP_MS       = 150;  // from one request of a worker to its next: at most ~33 a second for all
constexpr size_t MAX_LISTS = 200;  // saved TMDB lists (recommendations of old seeds are dropped first)

int64_t steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

int64_t nowSeconds() { return static_cast<int64_t>(std::time(nullptr)); }

std::string trimText(std::string text) {
    auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string baseUrl() {
#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
    // The desktop test harness points the app at its own fake TMDB
    if (const char* base = std::getenv("IPTV_TMDB_BASE")) return base;
#endif
    return "https://api.themoviedb.org/3";
}

std::filesystem::path dataDir() { return std::filesystem::path(ProgramConfig::instance().getConfigDir()) / "tmdb"; }

/// The gap between two requests of a worker; the desktop test harness shortens it for its fake TMDB
int gapMs() {
#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
    if (const char* gap = std::getenv("IPTV_TMDB_GAP")) return std::max(0, std::atoi(gap));
#endif
    return GAP_MS;
}

double number(const nlohmann::json& object, const char* key) {
    auto it = object.find(key);
    return it != object.end() && it->is_number() ? it->get<double>() : 0;
}

std::string text(const nlohmann::json& object, const char* key) {
    auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : "";
}

/// The detail screen's part of /movie/{id} or /tv/{id} with append_to_response=credits,recommendations,videos;
/// videoLanguage: the app's language ("tr"), whose trailers come first
TmdbDetails parseDetails(int type, const nlohmann::json& j, const std::string& videoLanguage) {
    TmdbDetails d;
    d.ok       = true;
    d.vote     = static_cast<float>(number(j, "vote_average"));
    d.votes    = static_cast<int>(number(j, "vote_count"));
    d.overview = text(j, "overview");
    if (auto c = j.find("belongs_to_collection"); c != j.end() && c->is_object())
        d.collection = static_cast<int>(number(*c, "id"));
    auto add = [](std::string& list, const std::string& name) {
        if (name.empty()) return;
        if (!list.empty()) list += ", ";
        list += name;
    };
    if (auto credits = j.find("credits"); credits != j.end() && credits->is_object()) {
        if (auto crew = credits->find("crew"); crew != credits->end() && crew->is_array())
            for (const auto& person : *crew)
                if (person.is_object() && text(person, "job") == "Director") add(d.directors, text(person, "name"));
        if (auto cast = credits->find("cast"); cast != credits->end() && cast->is_array()) {
            int count = 0;
            for (const auto& person : *cast) {
                if (count == 6) break;
                if (!person.is_object()) continue;
                add(d.cast, text(person, "name"));
                count++;
            }
        }
    }
    if (auto rec = j.find("recommendations"); rec != j.end() && rec->is_object())
        if (auto results = rec->find("results"); results != rec->end() && results->is_array())
            for (const auto& result : *results) {
                if (!result.is_object()) continue;
                std::string media = text(result, "media_type");
                int refType       = media == "tv" ? 2 : media == "movie" ? 1 : type;
                int id            = static_cast<int>(number(result, "id"));
                if (id > 0) d.recommendations.push_back({refType, id});
            }
    // Trailers and teasers on YouTube: the app's language first, then English; trailers before teasers and the
    // studio's own before the others, then TMDB's order (the newest first). A few, in case YouTube refuses one.
    if (auto videos = j.find("videos"); videos != j.end() && videos->is_object())
        if (auto results = videos->find("results"); results != videos->end() && results->is_array()) {
            struct Candidate {
                int rank;
                TmdbVideo video;
            };
            std::vector<Candidate> found;
            for (const auto& video : *results) {
                if (!video.is_object() || text(video, "site") != "YouTube") continue;
                std::string kind = text(video, "type"), key = text(video, "key");
                if ((kind != "Trailer" && kind != "Teaser") || key.empty()) continue;
                std::string language = text(video, "iso_639_1");
                auto official        = video.find("official");
                bool own             = official != video.end() && official->is_boolean() && official->get<bool>();
                int rank = (language == videoLanguage ? 0 : language == "en" ? 4 : 8) + (kind == "Trailer" ? 0 : 2) +
                           (own ? 0 : 1);
                found.push_back({rank, {key, text(video, "name")}});
            }
            std::stable_sort(found.begin(), found.end(),
                             [](const Candidate& a, const Candidate& b) { return a.rank < b.rank; });
            for (size_t i = 0; i < found.size() && i < 4; i++) d.trailers.push_back(found[i].video);
        }
    return d;
}

}  // namespace

TmdbService& TmdbService::instance() {
    // Never destroyed: a worker that could not stop in time must still find it while the app closes
    static auto* service = new TmdbService();
    return *service;
}

std::string TmdbService::apiKey() const {
    static const std::string key = []() {
        std::string found;
#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
        if (const char* env = std::getenv("IPTV_TMDB_KEY")) found = env;
#endif
        if (found.empty()) {
            // The user's own key wins over the built-in one
            std::ifstream in(std::filesystem::path(ProgramConfig::instance().getConfigDir()) / "tmdb_key.txt");
            std::getline(in, found);
        }
        found = trimText(found);
        if (found.empty()) found = TMDB_API_KEY;
        return found;
    }();
    return key;
}

bool TmdbService::hasKey() const { return !apiKey().empty(); }

bool TmdbService::enabled() const { return hasKey() && !rejected; }

std::string TmdbService::language() const {
    std::string locale = brls::Application::getLocale();
    if (locale.rfind("tr", 0) == 0) return "tr-TR";
    if (locale.rfind("it", 0) == 0) return "it-IT";
    if (locale.rfind("pt", 0) == 0) return "pt-BR";
    return "en-US";
}

void TmdbService::startWorkers() {
    if (!workers.empty() || stopping) return;
    this->loadLists();
    running = WORKERS;
    for (int i = 0; i < WORKERS; i++) workers.emplace_back([this, i]() { this->worker(i); });
    brls::Logger::info("TMDB: {} workers started", WORKERS);
}

void TmdbService::setPaused(bool value) {
    paused = value;
    if (!value) wake.notify_all();
}

void TmdbService::notifyChanged(bool now) {
    int64_t time = steadyMs();
    if (!now && time - lastNotify.load() < 2000) return;
    if (notifyQueued.exchange(true)) return;
    lastNotify = time;
    brls::sync([]() {
        auto& service        = TmdbService::instance();
        service.notifyQueued = false;
        service.changed.fire();
    });
}

void TmdbService::list(const std::string& path, int pages, int64_t maxAge, const ListCallback& done) {
    if (!enabled()) {
        if (done) done({});
        return;
    }
    this->startWorkers();
    std::vector<TmdbRef> cached;
    bool have = false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        auto it    = lists.find(path);
        bool fresh = false;
        if (it != lists.end()) {
            cached = it->second.refs;
            have   = true;
            fresh  = nowSeconds() - it->second.time < maxAge;
        }
        if (!fresh) {
            bool queued = false;
            for (auto& job : listJobs) {
                if (job.path != path) continue;
                if (!have && done) job.waiting.push_back(done);
                queued = true;
            }
            if (!queued) {
                ListJob job;
                job.path  = path;
                job.pages = std::max(1, pages);
                if (!have && done) job.waiting.push_back(done);
                listJobs.push_back(std::move(job));
                wake.notify_one();
            }
        }
    }
    if (have && done) done(cached);
}

void TmdbService::details(int type, int id, const DetailsCallback& done) {
    if (!enabled() || id <= 0) {
        if (done) done({});
        return;
    }
    this->startWorkers();
    int64_t cacheKey = key(type, id);
    TmdbDetails cached;
    bool have = false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = detailCache.find(cacheKey);
        if (it != detailCache.end()) {
            cached = it->second;
            have   = true;
        } else {
            bool queued = false;
            for (auto& job : detailJobs)
                if (job.type == type && job.id == id) {
                    job.waiting.push_back(done);
                    queued = true;
                }
            if (!queued) {
                DetailJob job;
                job.type = type;
                job.id   = id;
                job.waiting.push_back(done);
                detailJobs.push_back(std::move(job));
                wake.notify_one();
            }
        }
    }
    if (have && done) done(cached);
}

void TmdbService::clearData() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        lists.clear();
        listsDirty = true;
    }
    this->saveLists(true);
}

void TmdbService::loadLists() {
    if (listsLoaded) return;
    listsLoaded = true;
    std::ifstream in(dataDir() / "lists.json");
    if (!in) return;
    auto json = nlohmann::json::parse(in, nullptr, false);
    if (!json.is_object() || !json.contains("lists") || !json["lists"].is_object()) return;
    std::lock_guard<std::mutex> lock(mutex);
    for (auto it = json["lists"].begin(); it != json["lists"].end(); ++it) {
        if (!it->is_object()) continue;
        CachedList list;
        list.time = static_cast<int64_t>(number(*it, "t"));
        if (auto refs = it->find("r"); refs != it->end() && refs->is_array()) {
            for (const auto& ref : *refs)
                if (ref.is_array() && ref.size() == 2 && ref[0].is_number() && ref[1].is_number())
                    list.refs.push_back({ref[0].get<int>(), ref[1].get<int>()});
        }
        lists[it.key()] = std::move(list);
    }
}

void TmdbService::saveLists(bool force) {
    nlohmann::json json;
    {
        std::lock_guard<std::mutex> lock(mutex);
        int64_t now = nowSeconds();
        if (!listsDirty || (!force && now - listsSaved < 30)) return;
        listsDirty = false;
        listsSaved = now;
        // The oldest lists go first when there are too many
        std::vector<std::pair<int64_t, std::string>> ages;
        for (const auto& [path, list] : lists) ages.emplace_back(list.time, path);
        std::sort(ages.begin(), ages.end(), std::greater<>());
        if (ages.size() > MAX_LISTS) {
            for (size_t i = MAX_LISTS; i < ages.size(); i++) lists.erase(ages[i].second);
        }
        json["v"]     = 1;
        auto& entries = json["lists"];
        entries       = nlohmann::json::object();
        for (const auto& [path, list] : lists) {
            nlohmann::json refs = nlohmann::json::array();
            for (const auto& ref : list.refs) refs.push_back({ref.type, ref.id});
            entries[path] = {{"t", list.time}, {"r", refs}};
        }
    }
    static std::mutex fileMutex;
    std::lock_guard<std::mutex> fileLock(fileMutex);
    std::error_code ec;
    std::filesystem::create_directories(dataDir(), ec);
    auto file = dataDir() / "lists.json", temp = dataDir() / "lists.json.tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out) return;
        out << json.dump();
        if (!out) return;
    }
    std::filesystem::remove(file, ec);
    std::filesystem::rename(temp, file, ec);
}

void TmdbService::worker(int index) {
    (void)index;
    const std::string key  = apiKey();
    const bool bearer      = key.size() > 40;  // a v4 read token rather than a v3 key
    const std::string base = baseUrl();
    cpr::Session session;
    session.SetTimeout(cpr::Timeout{15000});
    session.SetConnectTimeout(cpr::ConnectTimeout{8000});
    session.SetVerifySsl(HTTP::VERIFY);
    session.SetProxies(cpr::Proxies{HTTP::PROXIES});
    cpr::Header header{{"User-Agent", "TsVitch/1.0"}, {"Accept", "application/json"}};
    if (bearer) header["Authorization"] = "Bearer " + key;
    session.SetHeader(header);
    session.SetProgressCallback(cpr::ProgressCallback(
        [this](cpr::cpr_pf_arg_t, cpr::cpr_pf_arg_t, cpr::cpr_pf_arg_t, cpr::cpr_pf_arg_t, intptr_t) -> bool {
            return !stopping.load();
        }));
    // The key never appears in a log: it is a parameter or a header, and urls are not logged
    auto get = [&](const std::string& path, cpr::Parameters params) {
        if (!bearer) params.Add({"api_key", key});
        session.SetUrl(cpr::Url{base + path});
        session.SetParameters(params);
        return session.Get();
    };
    int64_t lastRequest = 0;
    auto waitGap        = [this, &lastRequest](int gap) {
        while (!stopping && steadyMs() < lastRequest + gap) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        lastRequest = steadyMs();
        return !stopping.load();
    };

    while (!stopping) {
        ListJob job;
        DetailJob detailJob;
        bool haveJob = false, haveDetail = false;
        {
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait_for(lock, std::chrono::milliseconds(500),
                          [this]() { return stopping || !detailJobs.empty() || !listJobs.empty(); });
            if (stopping) break;
            if (!detailJobs.empty()) {
                detailJob = std::move(detailJobs.front());
                detailJobs.pop_front();
                haveDetail = true;
            } else if (!listJobs.empty()) {
                job = std::move(listJobs.front());
                listJobs.pop_front();
                haveJob = true;
            }
        }
        if (!haveJob && !haveDetail) {
            this->saveLists(false);
            continue;
        }
        if (paused) {
            // A video plays: put the job back and wait
            std::lock_guard<std::mutex> lock(mutex);
            if (haveDetail)
                detailJobs.push_front(std::move(detailJob));
            else
                listJobs.push_front(std::move(job));
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }

        if (haveDetail) {
            // A detail screen waits for it: one request with the cast and the recommendations
            TmdbDetails result;
            std::string path = std::string(detailJob.type == 1 ? "/movie/" : "/tv/") + std::to_string(detailJob.id);
            std::string lang = language();
            std::string videoLanguage  = lang.substr(0, 2);
            std::string videoLanguages = videoLanguage == "en" ? "en,null" : videoLanguage + ",en,null";
            if (waitGap(gapMs())) {
                auto r = get(path, cpr::Parameters{{"language", lang},
                                                   {"append_to_response", "credits,recommendations,videos"},
                                                   {"include_video_language", videoLanguages}});
                if (r.status_code == 401) rejected = true;
                if (r.status_code == 200) {
                    auto json = nlohmann::json::parse(r.text, nullptr, false);
                    if (json.is_object()) result = parseDetails(detailJob.type, json, videoLanguage);
                }
            }
            // TMDB leaves the overview empty when it has none in the app's language: the English one then
            if (result.ok && result.overview.empty() && lang != "en-US" && !stopping && waitGap(gapMs())) {
                auto r = get(path, cpr::Parameters{{"language", "en-US"}});
                if (r.status_code == 200) {
                    auto json = nlohmann::json::parse(r.text, nullptr, false);
                    if (json.is_object()) result.overview = text(json, "overview");
                }
            }
            if (stopping) break;
            if (result.ok) {
                std::lock_guard<std::mutex> lock(mutex);
                int64_t cacheKey = TmdbService::key(detailJob.type, detailJob.id);
                if (!detailCache.count(cacheKey)) detailOrder.push_back(cacheKey);
                detailCache[cacheKey] = result;
                while (detailOrder.size() > 40) {
                    detailCache.erase(detailOrder.front());
                    detailOrder.pop_front();
                }
            }
            brls::sync([waiting = detailJob.waiting, result]() {
                for (const auto& callback : waiting)
                    if (callback) callback(result);
            });
            continue;
        }

        // A list the screen waits for: its pages one after the other
        int type = job.path.rfind("tv", 0) == 0 || job.path.find("/tv/") != std::string::npos ? 2 : 1;
        std::vector<TmdbRef> refs;
        std::set<int64_t> seenRefs;
        bool ok = true;
        for (int page = 1; page <= job.pages && !stopping; page++) {
            if (!waitGap(gapMs())) break;
            auto r = get("/" + job.path, cpr::Parameters{{"language", language()}, {"page", std::to_string(page)}});
            if (r.status_code == 401) rejected = true;
            if (r.status_code != 200) {
                brls::Logger::warning("TMDB list {}: status {} {}", job.path, r.status_code, r.error.message);
                ok = page > 1;
                break;
            }
            auto json = nlohmann::json::parse(r.text, nullptr, false);
            if (!json.is_object() || !json.contains("results") || !json["results"].is_array()) {
                ok = page > 1;
                break;
            }
            for (const auto& result : json["results"]) {
                if (!result.is_object()) continue;
                std::string media = text(result, "media_type");
                if (media == "person") continue;
                int refType = media == "tv" ? 2 : media == "movie" ? 1 : type;
                int id      = static_cast<int>(number(result, "id"));
                if (id > 0 && seenRefs.insert(TmdbService::key(refType, id)).second) refs.push_back({refType, id});
            }
            if (page >= static_cast<int>(number(json, "total_pages"))) break;
        }
        if (stopping) break;
        if (ok) {
            std::lock_guard<std::mutex> lock(mutex);
            lists[job.path] = {nowSeconds(), refs};
            listsDirty      = true;
        } else {
            std::lock_guard<std::mutex> lock(mutex);
            auto it = lists.find(job.path);
            if (it != lists.end()) refs = it->second.refs;
        }
        if (!job.waiting.empty()) {
            brls::sync([waiting = job.waiting, refs]() {
                for (const auto& callback : waiting) callback(refs);
            });
        }
        if (ok) this->notifyChanged(true);
    }

    {
        std::lock_guard<std::mutex> lock(mutex);
        running--;
    }
    exited.notify_all();
}

void TmdbService::stop() {
    if (workers.empty()) return;
    stopping = true;
    wake.notify_all();
    bool all;
    {
        std::unique_lock<std::mutex> lock(mutex);
        all = exited.wait_for(lock, std::chrono::seconds(2), [this]() { return running == 0; });
    }
    // A request that cannot be cut (a name lookup) must not hold the app: such a worker is left behind
    for (auto& thread : workers) {
        if (all)
            thread.join();
        else
            thread.detach();
    }
    workers.clear();
    this->saveLists(true);
    brls::Logger::info("TMDB: stopped");
}

}  // namespace tsvitch
