#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <borealis/core/event.hpp>

namespace tsvitch {

/// A title in a TMDB list: 1 = movie, 2 = series
struct TmdbRef {
    int type = 1;
    int id   = 0;
};

/// A trailer of a title on YouTube
struct TmdbVideo {
    std::string key;   // the YouTube id
    std::string name;  // "Official Trailer", "Türkçe Altyazılı 1. Fragman"...
};

/// What the detail screen of a title shows from TMDB
struct TmdbDetails {
    bool ok        = false;
    float vote     = 0;
    int votes      = 0;
    int collection = 0;  // the film series of a movie
    std::string overview;
    std::string directors;  // "Name, Name" (movies)
    std::string cast;       // the first names of the cast
    std::vector<TmdbRef> recommendations;
    std::vector<TmdbVideo> trailers;  // on YouTube, the best first: the app's language, then English
};

/**
 * The app's connection to TMDB (themoviedb.org), for the Discover screen and the genre pages.
 *
 * This is the on-demand half of the TMDB client: the lists the screens ask for (trending, recommendations...)
 * and the per-title details (rating, cast, recommendations, trailers). A small pool of worker threads sends the
 * requests with a gap (about 30 a second in all) and stops at once when the app closes. Lists are kept on the SD
 * card; details are kept in memory while the app runs. Nothing goes to TMDB without a key (built in, or the
 * user's own in <config>/tmdb_key.txt).
 *
 * Ported from murat303/iptv-player, decoupled from that fork's catalogue/store layer.
 */
class TmdbService {
public:
    using ListCallback    = std::function<void(const std::vector<TmdbRef>&)>;
    using DetailsCallback = std::function<void(const TmdbDetails&)>;

    static TmdbService& instance();

    /// A key exists and TMDB has not been turned off
    bool enabled() const;
    bool hasKey() const;
    /// TMDB refused the key (401): nothing is asked until the app starts again
    bool keyRejected() const { return rejected; }

    /// Starts the workers (once) and asks for what the catalogue's titles miss on TMDB. UI thread; call it again
    /// when the catalogue changed (the Catalog changed event does this automatically once the workers run).
    void refresh();

    /// The app closes: the workers stop at once (a request on its way is cut)
    void stop();

    /// The catalogue's titles with TMDB data, and all of them (the progress of the first fetch)
    void progress(size_t& done, size_t& total) const;

    /// TMDB was turned off: nothing more is asked until refresh() starts it again
    void stopFetching();

    /// A video plays: the requests wait (so the stream keeps the bandwidth)
    void setPaused(bool paused);

    /// A TMDB list such as "trending/movie/week" or "movie/603/recommendations" (pages of 20). The saved copy comes
    /// at once, even an old one; a list older than maxAge is fetched again and the changed event fires then. No
    /// saved copy: done is called when the list arrived (empty on failure). done runs on the UI thread.
    void list(const std::string& path, int pages, int64_t maxAge, const ListCallback& done);

    /// The rating, cast, recommendations and trailers of one title (one request, kept in memory while the app runs);
    /// done runs on the UI thread, with ok false when TMDB is off or did not answer
    void details(int type, int id, const DetailsCallback& done);

    /// Forgets the saved TMDB lists (Settings)
    void clearData();

    /// New data arrived (at most every 2 s); UI thread
    brls::Event<>* getChangedEvent() { return &changed; }

    /// Static key for a (type, id) pair, used by the caches
    static int64_t key(int type, int id) { return (static_cast<int64_t>(type) << 32) | static_cast<uint32_t>(id); }

private:
    struct ListJob {
        std::string path;
        int pages = 1;
        std::vector<ListCallback> waiting;
    };
    struct CachedList {
        int64_t time = 0;
        std::vector<TmdbRef> refs;
    };
    struct DetailJob {
        int type = 1;
        int id   = 0;
        std::vector<DetailsCallback> waiting;
    };

    TmdbService() = default;
    void startWorkers();
    void worker(int index);
    void computePending();
    void notifyChanged(bool now);
    void loadLists();
    void saveLists(bool force);
    std::string apiKey() const;
    std::string language() const;

    mutable std::mutex mutex;
    std::condition_variable wake, exited;
    std::deque<ListJob> listJobs;
    std::deque<DetailJob> detailJobs;
    std::map<int64_t, TmdbDetails> detailCache;
    std::deque<int64_t> detailOrder;  // the oldest cached details go first
    std::deque<TmdbRef> pending;       // catalogue titles whose TMDB data is missing
    std::map<std::string, CachedList> lists;
    std::vector<std::thread> workers;
    int running         = 0;
    size_t total        = 0;
    size_t done         = 0;
    int failures        = 0;
    int64_t resumeAt    = 0;  // steady ms: catalogue requests wait until then (after errors, 429)
    bool storeReady     = false;
    bool refreshWaiting = false;
    bool listsDirty     = false;
    int64_t listsSaved  = 0;
    bool listsLoaded    = false;
    std::atomic<bool> stopping{false};
    std::atomic<bool> paused{false};
    std::atomic<bool> rejected{false};
    std::atomic<bool> notifyQueued{false};
    std::atomic<int64_t> lastNotify{0};
    brls::Event<> changed;
};

}  // namespace tsvitch
