#include "fragment/home_channels.hpp"

#include <algorithm>
#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>

#include "api/playlist_client.hpp"
#include "core/FavoriteManager.hpp"
#include "core/HistoryManager.hpp"
#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"
#include "utils/download_helper.hpp"
#include "view/channel_data_source.hpp"

using namespace brls::literals;

HomeChannels::HomeChannels(const std::string& text, const std::string& emptyMessage) : emptyMessage(emptyMessage) {
    this->inflateFromXMLRes("xml/fragment/home_channels.xml");
    title->setText(text);
    recyclingGrid->registerCell("Cell", []() { return RecyclingGridItemLiveVideoCard::create(); });

    this->registerAction("hints/toggle_favorite"_i18n, brls::BUTTON_X, [this](...) {
        this->toggleFavorite();
        return true;
    });
    this->registerAction("tsvitch/download/action"_i18n, brls::BUTTON_RT, [this](...) {
        auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(recyclingGrid->getFocusedItem());
        if (item) tsvitch::startChannelDownload(item->getChannel());
        return true;
    });
}

void HomeChannels::refresh() {
    const auto& channels = getChannels();
    if (channels.empty()) {
        recyclingGrid->setEmpty(emptyMessage);
        return;
    }
    recyclingGrid->setDataSource(
        new ChannelDataSource(channels, [this](const tsvitch::LiveM3u8ListResult& list, size_t index) {
            if (tsvitch::hasDetails(list[index])) {
                const std::string url = list[index].url;
                Intent::openDetails(list[index], [this, url, index]() { this->returnTo(url, index); });
                return;
            }
            // Adult content is not added to the history
            if (!ProgramConfig::instance().isAdultCategory(list[index].groupTitle))
                HistoryManager::get()->add(list[index]);
            Intent::openLive(list, index, [this]() { this->refresh(); });
        }));
}

void HomeChannels::returnTo(const std::string& url, size_t index) {
    const auto& channels = getChannels();
    const auto it        = std::find_if(channels.begin(), channels.end(),
                                        [&url](const tsvitch::LiveM3u8& channel) { return channel.url == url; });
    if (it != channels.end())
        index = it - channels.begin();
    else if (!channels.empty())
        index = std::min(index, channels.size() - 1);
    // The cards are reused for other items: the focus would move with them
    brls::Application::giveFocus(this->getTabBar());
    recyclingGrid->setDefaultCellFocus(channels.empty() ? 0 : index);
    refresh();
    if (!channels.empty()) brls::Application::giveFocus(recyclingGrid);
}

void HomeChannels::toggleFavorite() {
    auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(recyclingGrid->getFocusedItem());
    if (!item) return;
    const size_t index = item->getIndex();
    FavoriteManager::get()->toggle(item->getChannel());

    // Among the favorites the card disappears: keep the focus nearby
    if (&getChannels() != &FavoriteManager::get()->getFavorites()) {
        item->setFavoriteIcon(FavoriteManager::get()->isFavorite(item->getChannel().url));
        return;
    }
    const size_t count = getChannels().size();
    brls::Application::giveFocus(this->getTabBar());
    recyclingGrid->setDefaultCellFocus(count ? std::min(index, count - 1) : 0);
    refresh();
    if (count) brls::Application::giveFocus(recyclingGrid);
}

HomeFavorites::HomeFavorites() : HomeChannels("tsvitch/tabs/favorites"_i18n, "tsvitch/tabs/no_favorites"_i18n) {}

const tsvitch::LiveM3u8ListResult& HomeFavorites::getChannels() { return FavoriteManager::get()->getFavorites(); }

brls::View* HomeFavorites::create() { return new HomeFavorites(); }

HomeHistory::HomeHistory() : HomeChannels("tsvitch/tabs/history"_i18n, "tsvitch/tabs/no_history"_i18n) {}

const tsvitch::LiveM3u8ListResult& HomeHistory::getChannels() { return HistoryManager::get()->recent(); }

brls::View* HomeHistory::create() { return new HomeHistory(); }
