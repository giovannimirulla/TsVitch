#include "core/DownloadManager.hpp"

#include <algorithm>
#include <cctype>
#include <cpr/cpr.h>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <random>

#ifdef __SWITCH__
#include <switch.h>
#include <sys/statvfs.h>
#endif

#include "utils/file_helper.hpp"

namespace fs = std::filesystem;

#ifdef __SWITCH__
static constexpr size_t WRITE_BUFFER = 1024 * 1024;
#else
static constexpr size_t WRITE_BUFFER = 4 * 1024 * 1024;
#endif
static constexpr uint64_t RESERVED_SPACE = 100ULL * 1024 * 1024;
static constexpr int MAX_ATTEMPTS        = 5;  // consecutive attempts that did not receive anything

static std::string partPath(const DownloadItem& item) { return item.localPath + ".part"; }

static uint64_t fileSize(const std::string& path) {
    std::error_code ec;
    auto size = fs::file_size(fs::u8path(path), ec);
    return ec ? 0 : static_cast<uint64_t>(size);
}

static bool fileExists(const std::string& path) {
    std::error_code ec;
    return fs::exists(fs::u8path(path), ec);
}

static void removeFile(const std::string& path) {
    std::error_code ec;
    fs::remove(fs::u8path(path), ec);
}

static bool renameFile(const std::string& from, const std::string& to) {
    std::error_code ec;
    fs::rename(fs::u8path(from), fs::u8path(to), ec);
    return !ec;
}

DownloadManager::DownloadManager(std::string directory, std::string stateFile, size_t maxActive)
    : directory(std::move(directory)), stateFile(std::move(stateFile)), maxActive(maxActive) {
    load();
}

DownloadManager::~DownloadManager() { shutdown(); }

DownloadItem* DownloadManager::find(const std::string& id) {
    for (auto& item : items)
        if (item.id == id) return &item;
    return nullptr;
}

std::string DownloadManager::uniquePath(const std::string& title, const std::string& url) const {
    std::string name;
    for (unsigned char c : title) {
        if (c < 32 || c == 127) continue;
        name += std::string("\\/:*?\"<>|").find(static_cast<char>(c)) == std::string::npos ? static_cast<char>(c) : '_';
    }
    if (name.size() > 120) {
        size_t end = 120;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) --end;  // whole UTF-8 characters
        name.resize(end);
    }
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
    while (!name.empty() && (name.front() == '.' || name.front() == ' ')) name.erase(0, 1);
    if (name.empty()) name = "video";

    std::string path      = url.substr(0, url.find_first_of("?#"));
    std::string extension = path.substr(path.find_last_of('/') + 1);
    size_t dot            = extension.rfind('.');
    extension             = dot == std::string::npos ? "" : extension.substr(dot);
    if (extension.size() < 3 || extension.size() > 5 ||
        !std::all_of(extension.begin() + 1, extension.end(), [](unsigned char c) { return std::isalnum(c); }))
        extension = ".mp4";

    std::string candidate = directory + "/" + name + extension;
    for (int i = 2; fileExists(candidate) || std::any_of(items.begin(), items.end(), [&](const DownloadItem& item) {
                        return item.localPath == candidate;
                    });
         i++)
        candidate = directory + "/" + name + " (" + std::to_string(i) + ")" + extension;
    return candidate;
}

DownloadManager::StartResult DownloadManager::startDownload(const std::string& title, const std::string& url,
                                                            const std::string& imageUrl) {
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return StartResult::INVALID_URL;

    std::lock_guard<std::mutex> lock(mutex);
    for (auto it = items.begin(); it != items.end(); ++it) {
        if (it->url != url) continue;
        if (it->status == DownloadStatus::COMPLETED) {
            if (fileExists(it->localPath)) return StartResult::ALREADY_DOWNLOADED;
            items.erase(it);  // the file was removed by the user: download it again
            break;
        }
        if (it->status != DownloadStatus::PENDING && it->status != DownloadStatus::DOWNLOADING) {
            it->status = DownloadStatus::PENDING;
            it->error.clear();
            save();
            schedule();
        }
        return StartResult::ALREADY_QUEUED;
    }

    static std::mt19937_64 random{std::random_device{}()};
    DownloadItem item;
    item.id        = "download_" + std::to_string(random());
    item.title     = title;
    item.url       = url;
    item.imageUrl  = imageUrl;
    item.localPath = uniquePath(title, url);
    items.push_back(std::move(item));
    save();
    schedule();
    return StartResult::STARTED;
}

void DownloadManager::pauseDownload(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex);
    DownloadItem* item = find(id);
    if (!item || (item->status != DownloadStatus::PENDING && item->status != DownloadStatus::DOWNLOADING)) return;
    item->status = DownloadStatus::PAUSED;
    auto job     = jobs.find(id);
    if (job != jobs.end()) job->second.stop->store(true);
    wakeUp.notify_all();
    save();
}

void DownloadManager::resumeDownload(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex);
    DownloadItem* item = find(id);
    if (!item || item->status == DownloadStatus::COMPLETED || item->status == DownloadStatus::DOWNLOADING) return;
    item->status = DownloadStatus::PENDING;
    item->error.clear();
    save();
    schedule();
}

void DownloadManager::deleteDownload(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex);
    DownloadItem* item = find(id);
    if (!item) return;
    auto job = jobs.find(id);
    if (job != jobs.end()) {
        job->second.stop->store(true);  // its thread removes the partial file once it has closed it
        wakeUp.notify_all();
    } else {
        removeFile(partPath(*item));
    }
    if (item->status == DownloadStatus::COMPLETED) removeFile(item->localPath);
    items.erase(items.begin() + (item - items.data()));
    save();
}

std::vector<DownloadItem> DownloadManager::getAllDownloads() const {
    std::lock_guard<std::mutex> lock(mutex);
    return items;
}

bool DownloadManager::hasActiveDownloads() const {
    std::lock_guard<std::mutex> lock(mutex);
    return std::any_of(items.begin(), items.end(), [](const DownloadItem& item) {
        return item.status == DownloadStatus::PENDING || item.status == DownloadStatus::DOWNLOADING;
    });
}

void DownloadManager::start() {
    std::lock_guard<std::mutex> lock(mutex);
    closing = false;
    schedule();
}

void DownloadManager::shutdown() {
    std::vector<std::thread> threads;
    {
        std::lock_guard<std::mutex> lock(mutex);
        closing = true;
        for (auto& job : jobs) job.second.stop->store(true);
        wakeUp.notify_all();
    }
    // Each worker moves its own thread to endedThreads as its last action
    std::unique_lock<std::mutex> lock(mutex);
    wakeUp.wait(lock, [this] { return jobs.empty(); });
    threads.swap(endedThreads);
    save();
    lock.unlock();
    for (auto& thread : threads) thread.join();
}

// Starts as many waiting downloads as allowed. The mutex must be held.
void DownloadManager::schedule() {
    for (auto& item : items) {
        if (closing || jobs.size() >= maxActive) return;
        // A download that was paused and resumed waits for its previous thread to end
        if (item.status != DownloadStatus::PENDING || jobs.count(item.id)) continue;
        item.status = DownloadStatus::DOWNLOADING;
        auto stop   = std::make_shared<std::atomic<bool>>(false);
        Job& job    = jobs[item.id];
        job.stop    = stop;
        job.thread  = std::thread(&DownloadManager::run, this, item.id, stop);
    }
}

void DownloadManager::run(std::string id, std::shared_ptr<std::atomic<bool>> stop) {
    DownloadItem item;
    std::vector<std::thread> ended;
    {
        std::lock_guard<std::mutex> lock(mutex);
        ended.swap(endedThreads);
        if (DownloadItem* found = find(id)) item = *found;
    }
    for (auto& thread : ended) thread.join();

    std::string error;
    if (!item.id.empty()) {
        try {
            error = transfer(item, *stop);
        } catch (const std::exception& e) {
            error = e.what();
        }
    }

    bool finished = false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        DownloadItem* found = find(id);
        if (!found) {
            removeFile(partPath(item));
        } else if (closing || *stop) {
            if (found->status == DownloadStatus::DOWNLOADING) found->status = DownloadStatus::PENDING;
        } else {
            if (error.empty() && !renameFile(partPath(item), item.localPath)) error = "Cannot save the file";
            found->status = error.empty() ? DownloadStatus::COMPLETED : DownloadStatus::FAILED;
            found->error  = error;
            if (error.empty()) found->totalSize = found->downloadedSize;
            item     = *found;
            finished = true;
        }
        save();
    }
    if (finished && onFinished) onFinished(item);

    std::lock_guard<std::mutex> lock(mutex);
    endedThreads.push_back(std::move(jobs[id].thread));
    jobs.erase(id);
    schedule();
    wakeUp.notify_all();
}

uint64_t DownloadManager::freeSpace() const {
#ifdef __SWITCH__
    struct statvfs info;
    if (statvfs(directory.c_str(), &info) != 0) return UINT64_MAX;
    return static_cast<uint64_t>(info.f_bavail) * info.f_frsize;
#else
    std::error_code ec;
    auto info = fs::space(fs::u8path(directory), ec);
    return ec ? UINT64_MAX : static_cast<uint64_t>(info.available);
#endif
}

// Downloads to the partial file, resuming it when possible. Returns an error message, empty on success or stop.
std::string DownloadManager::transfer(const DownloadItem& item, const std::atomic<bool>& stop) {
    std::error_code ec;
    fs::create_directories(fs::u8path(directory), ec);
    const std::string path = partPath(item);

#ifdef __SWITCH__
    // FAT32 cannot hold files over 4 GB: this flag makes the system split them transparently
    if (!fileExists(path)) fsdevCreateFile(path.c_str(), 0, FsCreateOption_BigFile);
#endif

    std::string error;
    for (int attempt = 1; attempt <= MAX_ATTEMPTS && !stop; attempt++) {
        uint64_t offset = fileSize(path);

        std::ofstream file;
        std::string buffer;
        std::string fatal;  // not worth another attempt
        uint64_t written = offset, total = 0, received = 0, contentLength = 0;
        long status         = 0;
        bool started        = false;
        auto lastUpdate     = std::chrono::steady_clock::now();
        std::string contentType;

        auto flush = [&]() {
            file.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            buffer.clear();
            if (!file.good()) fatal = "Cannot write to the disk";
            return file.good();
        };
        auto publish = [&]() {
            std::lock_guard<std::mutex> lock(mutex);
            if (DownloadItem* found = find(item.id)) {
                found->downloadedSize = written;
                found->totalSize      = total;
            }
        };

        cpr::Session session;
        session.SetUrl(cpr::Url{item.url});
        session.SetHeader(cpr::Header{{"User-Agent", "tsvitch"}});
        session.SetConnectTimeout(cpr::ConnectTimeout{20000});
        session.SetLowSpeed(cpr::LowSpeed{1, 60});  // gives up after a minute without data
        if (offset) session.SetRange(cpr::Range{static_cast<std::int64_t>(offset)});
        if (configureSession) configureSession(session);

        session.SetHeaderCallback(cpr::HeaderCallback([&](const std::string_view& line, intptr_t) {
            std::string text(line);
            if (text.rfind("HTTP/", 0) == 0) {  // a new block, also after a redirect
                status        = std::atol(text.c_str() + std::min(text.size(), text.find(' ')));
                contentLength = 0;
                total         = 0;
                contentType.clear();
                return true;
            }
            size_t colon = text.find(':');
            if (colon == std::string::npos) return true;
            std::string key = text.substr(0, colon), value = text.substr(colon + 1);
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return std::tolower(c); });
            if (key == "content-length") contentLength = std::strtoull(value.c_str(), nullptr, 10);
            if (key == "content-type") contentType = value;
            if (key == "content-range" && value.find('/') != std::string::npos)
                total = std::strtoull(value.c_str() + value.find('/') + 1, nullptr, 10);
            return true;
        }));
        session.SetProgressCallback(cpr::ProgressCallback(
            [&](cpr::cpr_pf_arg_t, cpr::cpr_pf_arg_t, cpr::cpr_pf_arg_t, cpr::cpr_pf_arg_t, intptr_t) {
                return !stop.load();
            }));

        cpr::Response response = session.Download(cpr::WriteCallback([&](const std::string_view& data, intptr_t) {
            if (stop) return false;
            if (!started) {
                if (status != 200 && status != 206) return true;  // the body of an error page
                if (contentType.find("text/html") != std::string::npos ||
                    contentType.find("mpegurl") != std::string::npos) {
                    fatal = "The server did not return a video";
                    return false;
                }
                if (status == 200) {  // the server ignored the range: start again
                    offset = written = 0;
                    total            = contentLength;
                } else if (!total && contentLength) {
                    total = offset + contentLength;
                }
                if (total > written && total - written + RESERVED_SPACE > freeSpace()) {
                    fatal = "Not enough free space";
                    return false;
                }
                file.open(fs::u8path(path), std::ios::binary | (written ? std::ios::app : std::ios::trunc));
                if (!file) {
                    fatal = "Cannot write to the disk";
                    return false;
                }
                started = true;
                buffer.reserve(WRITE_BUFFER);
                publish();
            }
            buffer.append(data);
            written += data.size();
            received += data.size();
            if (buffer.size() >= WRITE_BUFFER - CURL_MAX_WRITE_SIZE && !flush()) return false;

            auto now = std::chrono::steady_clock::now();
            if (now - lastUpdate > std::chrono::milliseconds(500)) {
                lastUpdate = now;
                publish();
            }
            return true;
        }));

        if (started && !buffer.empty()) flush();
        file.close();
        if (started) publish();
        if (!fatal.empty()) return fatal;
        if (stop) return "";

        if (status == 416 && offset && total == offset) {  // everything was already there
            written = offset;
            publish();
            return "";
        }
        if (status == 416) {
            removeFile(path);
            error = "HTTP 416";
        } else if (status >= 400) {
            error = "HTTP " + std::to_string(status);
            // 403 too: providers that allow one connection refuse it until the player has released its own
            if (status < 500 && status != 403 && status != 408 && status != 429) return error;
        } else if (response.error) {
            error = response.error.message;
        } else if (!started) {
            error = "The server sent an empty file";
        } else if (total && written < total) {
            error = "Connection interrupted";
        } else {
            return "";
        }

        if (received) attempt = 0;
        std::unique_lock<std::mutex> lock(mutex);
        wakeUp.wait_for(lock, std::chrono::seconds(2 * (attempt + 1)), [&] { return stop.load(); });
    }
    return stop ? "" : error;
}

// The mutex must be held
void DownloadManager::save() {
    auto list = nlohmann::json::array();
    for (const auto& item : items) {
        list.push_back({{"id", item.id},
                        {"title", item.title},
                        {"url", item.url},
                        {"localPath", item.localPath},
                        {"imageUrl", item.imageUrl},
                        {"status", static_cast<int>(item.status)},
                        {"progress", item.progress()},
                        {"totalSize", item.totalSize},
                        {"downloadedSize", item.downloadedSize},
                        {"error", item.error}});
    }
    tsvitch::writeFileSafely(stateFile, list.dump(2, ' ', false, nlohmann::json::error_handler_t::replace));
}

void DownloadManager::load() {
    std::string data;
    if (!tsvitch::readFile(stateFile, data)) return;
    auto list = nlohmann::json::parse(data, nullptr, false);
    if (!list.is_array()) return;
    for (const auto& entry : list) {
        try {
            DownloadItem item;
            item.id             = entry.at("id").get<std::string>();
            item.url            = entry.at("url").get<std::string>();
            item.localPath      = entry.at("localPath").get<std::string>();
            item.title          = entry.value("title", "");
            item.imageUrl       = entry.value("imageUrl", "");
            item.error          = entry.value("error", "");
            item.totalSize      = entry.value("totalSize", uint64_t{0});
            item.downloadedSize = entry.value("downloadedSize", uint64_t{0});
            item.status         = static_cast<DownloadStatus>(entry.value("status", 0));
            if (item.status == DownloadStatus::COMPLETED) {
                if (!fileExists(item.localPath)) continue;
            } else {
                // Releases before 1.0 wrote directly to the final file
                if (!fileExists(partPath(item)) && fileExists(item.localPath))
                    renameFile(item.localPath, partPath(item));
                item.downloadedSize = fileSize(partPath(item));
                if (item.status == DownloadStatus::DOWNLOADING) item.status = DownloadStatus::PENDING;
                if (item.status == DownloadStatus::CANCELLED) item.status = DownloadStatus::PAUSED;
            }
            items.push_back(std::move(item));
        } catch (const std::exception&) {
            continue;  // skips a damaged entry and keeps the others
        }
    }
}
