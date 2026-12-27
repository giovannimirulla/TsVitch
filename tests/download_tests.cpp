// Checks DownloadManager against a real HTTP server (started by download_server.py)
#include <chrono>
#include <cpr/cpr.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <thread>

#include "core/DownloadManager.hpp"

namespace fs = std::filesystem;
using Result = DownloadManager::StartResult;

static int failures = 0;
#define CHECK(condition)                                                          \
    if (!(condition)) {                                                           \
        std::cerr << "download_tests.cpp:" << __LINE__ << ": " #condition "\n"; \
        failures++;                                                               \
    }

static const fs::path folder = fs::temp_directory_path() / "tsvitch-download-tests";

static std::string expected() {
    std::string data(1000000, '\0');
    for (size_t i = 0; i < data.size(); i++) data[i] = static_cast<char>((i * 7 + i / 251) % 256);
    return data;
}

static std::string content(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

static std::unique_ptr<DownloadManager> create(size_t maxActive = 2) {
    auto manager = std::make_unique<DownloadManager>(folder.string(), (folder / "downloads.json").string(), maxActive);
    manager->configureSession = [](cpr::Session& session) { session.SetProxies(cpr::Proxies{{"http", ""}}); };
    manager->start();
    return manager;
}

static DownloadItem get(DownloadManager& manager, const std::string& url) {
    for (auto& item : manager.getAllDownloads())
        if (item.url == url) return item;
    return {};
}

template <typename Condition>
static bool waitFor(Condition condition, int seconds = 30) {
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!condition()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

static bool waitStatus(DownloadManager& manager, const std::string& url, DownloadStatus status) {
    return waitFor([&] { return get(manager, url).status == status; });
}

int main(int, char** argv) {
    const std::string server = argv[1], data = expected();
    fs::remove_all(folder);

    {
        auto manager = create();
        std::atomic<int> finished{0};
        manager->onFinished = [&](const DownloadItem&) { finished++; };
        CHECK(manager->startDownload("x", "file:///etc/passwd") == Result::INVALID_URL);

        const std::string fast = server + "/redirect.mkv?token=1";
        CHECK(manager->startDownload("../a/b: c", fast) == Result::STARTED);
        CHECK(waitStatus(*manager, fast, DownloadStatus::COMPLETED));
        auto item = get(*manager, fast);
        CHECK(fs::path(item.localPath).parent_path() == folder);
        CHECK(fs::path(item.localPath).extension() == ".mkv");
        CHECK(content(item.localPath) == data);
        CHECK(manager->startDownload("again", fast) == Result::ALREADY_DOWNLOADED);
        CHECK(waitFor([&] { return finished == 1; }));

        // Pause really stops the transfer; resuming continues from there
        const std::string slow = server + "/slow.mp4";
        manager->startDownload("Same", slow);
        CHECK(waitFor([&] { return get(*manager, slow).downloadedSize > 200000; }));
        manager->pauseDownload(get(*manager, slow).id);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        auto paused = get(*manager, slow).downloadedSize;
        std::this_thread::sleep_for(std::chrono::milliseconds(700));
        CHECK(get(*manager, slow).status == DownloadStatus::PAUSED);
        CHECK(get(*manager, slow).downloadedSize == paused && paused < data.size());
        manager->resumeDownload(get(*manager, slow).id);
        manager->pauseDownload(get(*manager, slow).id);
        manager->resumeDownload(get(*manager, slow).id);  // quick changes must not block or start twice
        CHECK(waitStatus(*manager, slow, DownloadStatus::COMPLETED));
        CHECK(content(get(*manager, slow).localPath) == data);

        // Same title, interrupted connections
        const std::string drop = server + "/drop.mp4";
        manager->startDownload("Same", drop);
        CHECK(waitStatus(*manager, drop, DownloadStatus::COMPLETED));
        CHECK(get(*manager, drop).localPath != get(*manager, slow).localPath);
        CHECK(content(get(*manager, drop).localPath) == data);

        // The provider refuses a second connection for a while
        manager->startDownload("Busy", server + "/busy.mp4");
        CHECK(waitStatus(*manager, server + "/busy.mp4", DownloadStatus::COMPLETED));
        CHECK(content(get(*manager, server + "/busy.mp4").localPath) == data);

        // Errors
        for (const char* path : {"/missing.mp4", "/html.mp4", "/huge.mp4"}) {
            manager->startDownload("error", server + path);
            CHECK(waitStatus(*manager, server + path, DownloadStatus::FAILED));
            CHECK(!get(*manager, server + path).error.empty());
            manager->deleteDownload(get(*manager, server + path).id);
        }

        // Deleting removes the files, also while downloading
        const std::string file = get(*manager, slow).localPath;
        manager->deleteDownload(get(*manager, slow).id);
        CHECK(!fs::exists(file));
        manager->startDownload("deleted", slow);
        CHECK(waitFor([&] { return get(*manager, slow).downloadedSize > 100000; }));
        const std::string part = get(*manager, slow).localPath + ".part";
        manager->deleteDownload(get(*manager, slow).id);
        CHECK(waitFor([&] { return !fs::exists(part); }));

        // Closing the app during a download
        manager->startDownload("Resumed", slow);
        manager->startDownload("Resumed too", server + "/norange.mp4");
        manager->startDownload("Queued", server + "/slow.mp4?2");
        CHECK(waitFor([&] { return get(*manager, slow).downloadedSize > 300000; }));
        CHECK(get(*manager, server + "/slow.mp4?2").status == DownloadStatus::PENDING);
    }
    {
        auto manager = create();
        CHECK(get(*manager, server + "/slow.mp4").downloadedSize > 0);
        for (const char* path : {"/slow.mp4", "/norange.mp4", "/slow.mp4?2"}) {
            CHECK(waitStatus(*manager, server + path, DownloadStatus::COMPLETED));
            CHECK(content(get(*manager, server + path).localPath) == data);
        }
        CHECK(waitFor([&] { return !manager->hasActiveDownloads(); }));
    }

    // State written by a release before 1.0: partial data in the final file, and a damaged entry
    fs::remove_all(folder);
    fs::create_directories(folder);
    std::ofstream(folder / "old.mp4", std::ios::binary) << data.substr(0, 500000);
    std::ofstream(folder / "full.mp4.part", std::ios::binary) << data;
    std::ofstream(folder / "downloads.json")
        << nlohmann::json{{{"id", "1"}, {"title", "Old"}, {"url", server + "/fast.mp4"}, {"status", 2},
                           {"localPath", (folder / "old.mp4").string()}, {"progress", 50.0}},
                          {{"id", "2"}, {"title", "Full"}, {"url", server + "/fast.mp4?2"}, {"status", 1},
                           {"localPath", (folder / "full.mp4").string()}},
                          {{"id", 3}}};
    {
        auto manager = create();
        CHECK(manager->getAllDownloads().size() == 2);
        CHECK(get(*manager, server + "/fast.mp4").status == DownloadStatus::PAUSED);
        manager->resumeDownload("1");
        CHECK(waitStatus(*manager, server + "/fast.mp4", DownloadStatus::COMPLETED));
        CHECK(waitStatus(*manager, server + "/fast.mp4?2", DownloadStatus::COMPLETED));
        CHECK(content((folder / "old.mp4").string()) == data);
        CHECK(content((folder / "full.mp4").string()) == data);
    }
    fs::remove_all(folder);
    if (failures) return 1;
    std::cout << "All download tests passed\n";
}
