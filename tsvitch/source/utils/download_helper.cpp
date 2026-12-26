#include "utils/download_helper.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/logger.hpp>
#include <borealis/core/thread.hpp>
#include <fmt/format.h>

#include "core/DownloadManager.hpp"
#include "core/DownloadProgressManager.hpp"
#include "utils/stream_helper.hpp"

using namespace brls::literals;

namespace tsvitch {

static std::string formatMegabytes(size_t bytes) { return fmt::format("{:.1f} MB", bytes / (1024.0 * 1024.0)); }

void startChannelDownloadWithUi(const LiveM3u8& channel) {
    if (isXtreamSeriesPlaceholder(channel.url)) {
        showSeriesDownloadHint();
        return;
    }
    if (isLiveStream(channel.url, channel.title)) {
        showLiveStreamDownloadError();
        return;
    }

    auto onProgress = [](const std::string& id, float progress, size_t downloaded, size_t total) {
        std::string percent = fmt::format("{:.1f}%", progress);
        std::string status  = total > 0 ? formatMegabytes(downloaded) + " / " + formatMegabytes(total)
                                        : formatMegabytes(downloaded);
        brls::sync([id, progress, percent, status]() {
            DownloadProgressManager::getInstance()->updateProgress(id, progress, status, percent);
        });
    };
    auto onComplete = [](const std::string& id, const std::string& filePath) {
        brls::sync([id, filePath]() {
            DownloadProgressManager::getInstance()->hideDownloadProgress(id);
            brls::Application::notify(filePath == "Already completed" ? "tsvitch/download/already"_i18n
                                                                      : "tsvitch/download/completed"_i18n);
        });
    };
    auto onError = [](const std::string& id, const std::string& error) {
        brls::Logger::error("Download {} failed: {}", id, error);
        brls::sync([id, error]() {
            DownloadProgressManager::getInstance()->hideDownloadProgress(id);
            brls::Application::notify("tsvitch/download/error"_i18n + ": " + error);
        });
    };

    std::string id = DownloadManager::instance().startDownload(channel.title, channel.url, channel.logo, onProgress,
                                                               onComplete, onError);
    if (id.empty()) {
        brls::Application::notify("tsvitch/download/start_error"_i18n);
        return;
    }
    if (DownloadManager::instance().getDownload(id).status == DownloadStatus::COMPLETED) return;

    DownloadProgressManager::getInstance()->showDownloadProgress(id, channel.title, channel.url);
    brls::Application::notify("tsvitch/download/started"_i18n + ": " + channel.title);
}

}  // namespace tsvitch
