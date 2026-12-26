#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cpr {
class Session;
}

// The numeric values are stored in downloads.json
enum class DownloadStatus { PENDING, DOWNLOADING, PAUSED, COMPLETED, FAILED, CANCELLED };

struct DownloadItem {
    std::string id;
    std::string title;
    std::string url;
    std::string localPath;  // final file; data is kept in localPath + ".part" until it is complete
    std::string imageUrl;
    std::string error;
    DownloadStatus status  = DownloadStatus::PENDING;
    uint64_t totalSize      = 0;  // 0 when the server does not tell
    uint64_t downloadedSize = 0;

    float progress() const {
        if (status == DownloadStatus::COMPLETED) return 100.0f;
        return totalSize ? static_cast<float>(100.0 * downloadedSize / totalSize) : 0.0f;
    }
};

// Queue of resumable downloads. Every method can be called from any thread.
class DownloadManager {
public:
    enum class StartResult { STARTED, ALREADY_QUEUED, ALREADY_DOWNLOADED, INVALID_URL };

    DownloadManager(std::string directory, std::string stateFile, size_t maxActive);
    // Stops the transfers; unfinished downloads stay in the queue for the next launch
    ~DownloadManager();

    static DownloadManager& instance();

    StartResult startDownload(const std::string& title, const std::string& url, const std::string& imageUrl = "");
    void pauseDownload(const std::string& id);
    void resumeDownload(const std::string& id);
    // Removes a download, finished or not, together with its files
    void deleteDownload(const std::string& id);

    std::vector<DownloadItem> getAllDownloads() const;
    bool hasActiveDownloads() const;

    // Resumes what was interrupted by closing the app
    void start();
    // Interrupts every transfer and waits for them to end
    void shutdown();

    // Called from a worker thread when a download completes or fails
    std::function<void(const DownloadItem&)> onFinished;
    // Applies proxy and TLS options to each transfer
    std::function<void(cpr::Session&)> configureSession;

private:
    struct Job {
        std::shared_ptr<std::atomic<bool>> stop;
        std::thread thread;
    };

    void load();
    void save();
    void schedule();
    void run(std::string id, std::shared_ptr<std::atomic<bool>> stop);
    std::string transfer(const DownloadItem& item, const std::atomic<bool>& stop);
    DownloadItem* find(const std::string& id);
    std::string uniquePath(const std::string& title, const std::string& url) const;
    uint64_t freeSpace() const;

    std::string directory;
    std::string stateFile;
    size_t maxActive;

    mutable std::mutex mutex;
    std::condition_variable wakeUp;  // interrupts the pause between two attempts
    std::vector<DownloadItem> items;
    std::map<std::string, Job> jobs;
    std::vector<std::thread> endedThreads;
    bool closing = false;
};
