#include "view/download_item_cell.hpp"

#include <borealis/core/i18n.hpp>
#include <fmt/format.h>

#include "utils/image_helper.hpp"

using namespace brls::literals;

static std::string formatSize(uint64_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB"};
    double size         = static_cast<double>(bytes);
    int unit            = 0;
    while (size >= 1024 && unit < 3) {
        size /= 1024;
        unit++;
    }
    return fmt::format(unit ? "{:.1f} {}" : "{:.0f} {}", size, units[unit]);
}

static std::string describeStatus(const DownloadItem& item) {
    std::string status;
    switch (item.status) {
        case DownloadStatus::PENDING:
            status = "tsvitch/download/status/queued"_i18n;
            break;
        case DownloadStatus::DOWNLOADING:
            status = "tsvitch/download/status/downloading"_i18n;
            break;
        case DownloadStatus::COMPLETED:
            return "tsvitch/download/status/completed"_i18n + "  ·  " + formatSize(item.totalSize);
        case DownloadStatus::FAILED:
            return "tsvitch/download/status/failed"_i18n + ": " + item.error;
        default:
            status = "tsvitch/download/status/paused"_i18n;
            break;
    }
    if (item.totalSize)
        return fmt::format("{}  ·  {:.0f}%  ·  {} / {}", status, item.progress(), formatSize(item.downloadedSize),
                           formatSize(item.totalSize));
    return item.downloadedSize ? status + "  ·  " + formatSize(item.downloadedSize) : status;
}

DownloadItemCell::DownloadItemCell() { this->inflateFromXMLRes("xml/views/download_item_cell.xml"); }

DownloadItemCell::~DownloadItemCell() { ImageHelper::clear(imageView); }

void DownloadItemCell::setDownloadItem(const DownloadItem& item) {
    titleLabel->setText(item.title);
    statusLabel->setText(describeStatus(item));

    const bool active = item.status == DownloadStatus::DOWNLOADING;
    spinner->setVisibility(active ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    progressBar->setVisibility(item.status == DownloadStatus::COMPLETED || item.status == DownloadStatus::FAILED
                                   ? brls::Visibility::GONE
                                   : brls::Visibility::VISIBLE);
    progressValue->setWidthPercentage(item.progress());

    if (item.imageUrl != imageUrl) {
        imageUrl = item.imageUrl;
        if (imageUrl.rfind("http", 0) == 0) ImageHelper::with(imageView)->load(imageUrl);
    }
}

void DownloadItemCell::prepareForReuse() { imageView->setImageFromRes("pictures/video-card-bg.png"); }

void DownloadItemCell::cacheForReuse() {
    imageUrl.clear();
    ImageHelper::clear(imageView);
}

RecyclingGridItem* DownloadItemCell::create() { return new DownloadItemCell(); }
