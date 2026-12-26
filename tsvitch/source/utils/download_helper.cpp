#include "utils/download_helper.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/logger.hpp>
#include <borealis/core/thread.hpp>
#include <borealis/views/dialog.hpp>

#include "api/tsvitch/util/http.hpp"
#include "core/DownloadManager.hpp"
#include "utils/config_helper.hpp"
#include "utils/stream_helper.hpp"

using namespace brls::literals;

DownloadManager& DownloadManager::instance() {
#ifdef __SWITCH__
    constexpr size_t MAX_ACTIVE = 1;
#else
    constexpr size_t MAX_ACTIVE = 2;
#endif
    static const std::string directory = ProgramConfig::instance().getConfigDir() + "/downloads";
    static DownloadManager manager(directory, directory + "/downloads.json", MAX_ACTIVE);
    return manager;
}

namespace tsvitch {

void initDownloads() {
    auto& manager            = DownloadManager::instance();
    manager.configureSession = [](cpr::Session& session) {
        session.SetProxies(HTTP::PROXIES);
        session.SetOption(CPR_SSL);
    };
    manager.onFinished = [](const DownloadItem& item) {
        brls::Logger::info("Download {} finished: {}", item.id, item.error.empty() ? "ok" : item.error);
        brls::sync([item]() {
            brls::Application::notify(
                (item.error.empty() ? "tsvitch/download/completed"_i18n : "tsvitch/download/error"_i18n) + ": " +
                item.title);
        });
    };
    manager.start();
}

void startChannelDownload(const LiveM3u8& channel) {
    if (isXtreamSeriesPlaceholder(channel.url)) {
        brls::Application::notify("tsvitch/download/series_hint"_i18n);
        return;
    }
    if (isLiveStream(channel)) {
        auto* dialog = new brls::Dialog("tsvitch/download/live_error"_i18n);
        dialog->addButton("hints/ok"_i18n, []() {});
        dialog->open();
        return;
    }
    switch (DownloadManager::instance().startDownload(channel.title, channel.url, channel.logo)) {
        case DownloadManager::StartResult::STARTED:
            brls::Application::notify("tsvitch/download/started"_i18n + ": " + channel.title);
            break;
        case DownloadManager::StartResult::ALREADY_QUEUED:
            brls::Application::notify("tsvitch/download/in_progress"_i18n);
            break;
        case DownloadManager::StartResult::ALREADY_DOWNLOADED:
            brls::Application::notify("tsvitch/download/already"_i18n);
            break;
        case DownloadManager::StartResult::INVALID_URL:
            brls::Application::notify("tsvitch/download/start_error"_i18n);
            break;
    }
}

}  // namespace tsvitch
