#include "fragment/home_channels.hpp"

#include <algorithm>
#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/touch/tap_gesture.hpp>
#include <borealis/views/dialog.hpp>

#include "api/playlist_client.hpp"
#include "core/FavoriteManager.hpp"
#include "core/HistoryManager.hpp"
#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"
#include "utils/download_helper.hpp"
#include "view/channel_data_source.hpp"
#include "view/custom_button.hpp"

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
    const auto& channels = visibleChannels();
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
    const auto& channels = visibleChannels();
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

const tsvitch::LiveM3u8* HomeChannels::focusedChannel() {
    auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(recyclingGrid->getFocusedItem());
    return item ? &item->getChannel() : nullptr;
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
    const size_t count = visibleChannels().size();
    brls::Application::giveFocus(this->getTabBar());
    recyclingGrid->setDefaultCellFocus(count ? std::min(index, count - 1) : 0);
    refresh();
    if (count) brls::Application::giveFocus(recyclingGrid);
}

namespace {
int kindOf(const tsvitch::LiveM3u8& c) { return (c.type == 1 || c.type == 2) ? c.type : 0; }
const char* kindLabel(int kind) {
    switch (kind) {
        case 1: return "tsvitch/xtream/content/movies";
        case 2: return "tsvitch/xtream/content/series";
        default: return "tsvitch/xtream/content/live";
    }
}
}  // namespace

HomeFavorites::HomeFavorites() : HomeChannels("tsvitch/tabs/favorites"_i18n, "tsvitch/tabs/no_favorites"_i18n) {
    // L and R move between the kinds when more than one is present
    this->registerAction(
        "", brls::BUTTON_LB, [this](brls::View*) { this->stepKind(-1); return true; }, true);
    this->registerAction(
        "", brls::BUTTON_RB, [this](brls::View*) { this->stepKind(1); return true; }, true);
}

const tsvitch::LiveM3u8ListResult& HomeFavorites::getChannels() { return FavoriteManager::get()->getFavorites(); }

const tsvitch::LiveM3u8ListResult& HomeFavorites::visibleChannels() {
    const auto& all = FavoriteManager::get()->getFavorites();
    if (selectedKind < 0) return all;
    filtered.clear();
    for (const auto& c : all)
        if (kindOf(c) == selectedKind) filtered.push_back(c);
    return filtered;
}

void HomeFavorites::onCreate() { this->rebuild(); }

void HomeFavorites::onShow() { this->rebuild(); }

void HomeFavorites::rebuild() {
    const auto& all = FavoriteManager::get()->getFavorites();
    kinds.clear();
    for (int k : {0, 1, 2})
        if (std::any_of(all.begin(), all.end(), [k](const tsvitch::LiveM3u8& c) { return kindOf(c) == k; }))
            kinds.push_back(k);
    // One kind (or none) needs no chips; more than one is filtered a kind at a time
    if (kinds.size() <= 1) {
        selectedKind = -1;
        kindViews.clear();
        kindsBox->clearViews();
        kindsBox->setVisibility(brls::Visibility::GONE);
        this->refresh();
        return;
    }
    if (std::find(kinds.begin(), kinds.end(), selectedKind) == kinds.end()) selectedKind = kinds.front();

    kindViews.clear();
    kindsBox->clearViews();
    for (int k : kinds) {
        auto* chip = new CustomButton();
        chip->setFocusable(true);
        chip->setHeight(38);
        chip->setPaddingLeft(16);
        chip->setPaddingRight(16);
        chip->setMarginRight(10);
        chip->setMarginBottom(10);
        chip->setCornerRadius(8);
        chip->setHighlightCornerRadius(8);
        chip->setHideHighlightBackground(true);
        chip->setAlignItems(brls::AlignItems::CENTER);
        chip->setJustifyContent(brls::JustifyContent::CENTER);
        auto* label = new brls::Label();
        label->setFontSize(17);
        label->setSingleLine(true);
        label->setText(brls::getStr(kindLabel(k)));
        chip->addView(label);
        chip->registerClickAction([this, k](brls::View*) { this->selectKind(k); return true; });
        chip->addGestureRecognizer(new brls::TapGestureRecognizer(chip));
        kindsBox->addView(chip);
        kindViews.push_back(chip);
    }
    kindsBox->setVisibility(brls::Visibility::VISIBLE);
    this->selectKind(selectedKind);
}

void HomeFavorites::selectKind(int kind) {
    selectedKind = kind;
    auto theme = brls::Application::getTheme();
    for (size_t i = 0; i < kinds.size() && i < kindViews.size(); i++) {
        bool on = kinds[i] == kind;
        kindViews[i]->setBackgroundColor(theme[on ? "color/tsvitch" : "color/grey_1"]);
        if (!kindViews[i]->getChildren().empty())
            if (auto* label = dynamic_cast<brls::Label*>(kindViews[i]->getChildren()[0]))
                label->setTextColor(theme[on ? "color/on_tsvitch" : "brls/text"]);
    }
    this->refresh();
}

void HomeFavorites::stepKind(int delta) {
    if (kinds.size() <= 1) return;
    auto it      = std::find(kinds.begin(), kinds.end(), selectedKind);
    size_t index = it == kinds.end() ? 0 : it - kinds.begin();
    index        = (index + kinds.size() + delta) % kinds.size();
    this->selectKind(kinds[index]);
}

brls::View* HomeFavorites::create() { return new HomeFavorites(); }

HomeHistory::HomeHistory() : HomeChannels("tsvitch/tabs/history"_i18n, "tsvitch/tabs/no_history"_i18n) {}

const tsvitch::LiveM3u8ListResult& HomeHistory::getChannels() { return HistoryManager::get()->recent(); }

void HomeHistory::onCreate() {
    HomeChannels::onCreate();
    if (wired) return;
    wired = true;
    // History alone can be emptied, one item (Y) or all of it (the button)
    clearButton->setVisibility(brls::Visibility::VISIBLE);
    clearButton->registerClickAction([this](brls::View*) {
        this->confirmClear();
        return true;
    });
    clearButton->addGestureRecognizer(new brls::TapGestureRecognizer(clearButton));
    this->registerAction("tsvitch/history/remove"_i18n, brls::BUTTON_Y, [this](...) {
        this->removeFocused();
        return true;
    });
}

void HomeHistory::removeFocused() {
    auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(recyclingGrid->getFocusedItem());
    if (!item) return;
    const std::string url = item->getChannel().url;
    const size_t index    = item->getIndex();
    HistoryManager::get()->remove(url);
    brls::Application::notify("tsvitch/history/removed"_i18n);
    returnTo(url, index);
}

void HomeHistory::confirmClear() {
    if (getChannels().empty()) return;
    // "Cancel" comes first so it keeps the focus: a quick press clears nothing by accident
    auto* dialog = new brls::Dialog("tsvitch/history/clear_confirm"_i18n);
    dialog->addButton("hints/cancel"_i18n, []() {});
    dialog->addButton("tsvitch/history/clear_all"_i18n, [this]() {
        HistoryManager::get()->clearAll();
        brls::Application::giveFocus(this->getTabBar());
        this->refresh();
    });
    dialog->open();
}

brls::View* HomeHistory::create() { return new HomeHistory(); }
