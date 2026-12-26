#include "fragment/home_downloads.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/views/dialog.hpp>
#include <fstream>

#include "utils/activity_helper.hpp"
#include "view/download_item_cell.hpp"
#include "view/recycling_grid.hpp"

using namespace brls::literals;

class DownloadDataSource : public RecyclingGridDataSource {
public:
    DownloadDataSource(std::vector<DownloadItem> items, std::function<void(const DownloadItem&)> onSelected)
        : items(std::move(items)), onSelected(std::move(onSelected)) {}

    size_t getItemCount() override { return items.size(); }

    RecyclingGridItem* cellForRow(RecyclingGrid* recycler, size_t index) override {
        auto* cell = (DownloadItemCell*)recycler->dequeueReusableCell("Cell");
        cell->setDownloadItem(items[index]);
        return cell;
    }

    void onItemSelected(RecyclingGrid*, size_t index) override {
        if (index < items.size()) onSelected(items[index]);
    }

    void clearData() override { items.clear(); }

    std::vector<DownloadItem> items;

private:
    std::function<void(const DownloadItem&)> onSelected;
};

HomeDownloads::HomeDownloads() {
    this->inflateFromXMLRes("xml/fragment/home_downloads.xml");
    recyclingGrid->registerCell("Cell", []() { return DownloadItemCell::create(); });
    refreshTimer.setCallback([this]() { this->refresh(); });
}

HomeDownloads::~HomeDownloads() { refreshTimer.stop(); }

void HomeDownloads::onCreate() {
    refresh();
    refreshTimer.start(500);
}

void HomeDownloads::onShow() { refresh(); }

void HomeDownloads::refresh() {
    auto items = DownloadManager::instance().getAllDownloads();
    std::vector<std::string> ids;
    for (const auto& item : items) ids.push_back(item.id);

    if (items.empty()) {
        if (!shownIds.empty() || !dynamic_cast<DownloadDataSource*>(recyclingGrid->getDataSource())) {
            recyclingGrid->setDataSource(new DownloadDataSource({}, nullptr));
            recyclingGrid->setEmpty("tsvitch/tabs/no_downloads"_i18n);
            shownIds.clear();
        }
        return;
    }
    if (ids != shownIds) {
        shownIds = ids;
        recyclingGrid->setDataSource(
            new DownloadDataSource(std::move(items), [this](const DownloadItem& item) { this->showMenu(item); }));
        return;
    }

    // Same list: update the visible cells in place, which keeps focus and scrolling
    auto* source = dynamic_cast<DownloadDataSource*>(recyclingGrid->getDataSource());
    if (!source) return;
    source->items = std::move(items);
    for (auto* view : recyclingGrid->getGridItems()) {
        auto* cell = dynamic_cast<DownloadItemCell*>(view);
        if (cell && cell->getIndex() < source->items.size()) cell->setDownloadItem(source->items[cell->getIndex()]);
    }
}

void HomeDownloads::showMenu(const DownloadItem& item) {
    auto* dialog         = new brls::Dialog(item.title);
    const std::string id = item.id;
    switch (item.status) {
        case DownloadStatus::PENDING:
        case DownloadStatus::DOWNLOADING:
            dialog->addButton("tsvitch/download/pause"_i18n, [id]() { DownloadManager::instance().pauseDownload(id); });
            break;
        case DownloadStatus::COMPLETED:
            dialog->addButton("tsvitch/download/play"_i18n, [this, item]() { this->play(item); });
            break;
        default:
            dialog->addButton("tsvitch/download/resume"_i18n,
                              [id]() { DownloadManager::instance().resumeDownload(id); });
            break;
    }
    dialog->addButton("tsvitch/download/delete"_i18n, [id]() { DownloadManager::instance().deleteDownload(id); });
    dialog->addButton("hints/cancel"_i18n, []() {});
    dialog->open();
}

void HomeDownloads::play(const DownloadItem& item) {
    if (!std::ifstream(item.localPath)) {
        brls::Application::notify("tsvitch/download/file_missing"_i18n);
        return;
    }
    tsvitch::LiveM3u8 video;
    video.title = item.title;
    video.logo  = item.imageUrl;
    video.type  = 1;
    video.url   = item.localPath;
    Intent::openLive({video}, 0, nullptr);
}

brls::View* HomeDownloads::create() { return new HomeDownloads(); }
