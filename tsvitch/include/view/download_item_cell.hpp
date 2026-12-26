#pragma once

#include <borealis/core/bind.hpp>
#include <borealis/views/image.hpp>
#include <borealis/views/label.hpp>
#include <borealis/views/progress_spinner.hpp>
#include <borealis/views/rectangle.hpp>

#include "core/DownloadManager.hpp"
#include "view/recycling_grid.hpp"

class DownloadItemCell : public RecyclingGridItem {
public:
    DownloadItemCell();
    ~DownloadItemCell() override;

    void setDownloadItem(const DownloadItem& item);

    void prepareForReuse() override;
    void cacheForReuse() override;

    static RecyclingGridItem* create();

private:
    BRLS_BIND(brls::Label, titleLabel, "download_item/title");
    BRLS_BIND(brls::Label, statusLabel, "download_item/status");
    BRLS_BIND(brls::Box, progressBar, "download_item/progress");
    BRLS_BIND(brls::Rectangle, progressValue, "download_item/progress/value");
    BRLS_BIND(brls::ProgressSpinner, spinner, "download_item/spinner");
    BRLS_BIND(brls::Image, imageView, "download_item/image");

    std::string imageUrl;
};
