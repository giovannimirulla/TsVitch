#include "fragment/home_live.hpp"

#include <algorithm>
#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/touch/tap_gesture.hpp>
#include <borealis/views/dialog.hpp>
#include <ctime>

#include "api/playlist_client.hpp"
#include "core/DownloadManager.hpp"
#include "core/FavoriteManager.hpp"
#include "core/HistoryManager.hpp"
#include "utils/config_helper.hpp"
#include "utils/download_helper.hpp"
#include "utils/stream_helper.hpp"
#include "view/channel_data_source.hpp"
#include "view/custom_button.hpp"
#include "view/live_preview.hpp"
#include "view/svg_image.hpp"

using namespace brls::literals;

// A M3U playlist often holds links that expire: it is loaded again when the tab is shown after this time
static constexpr long long M3U_REFRESH_SECONDS = 15 * 60;

static constexpr float CATEGORIES_WIDTH = 270;
static constexpr float LIVE_LIST_WIDTH  = 460;

class GroupCell : public RecyclingGridItem {
public:
    GroupCell() {
        this->inflateFromXMLRes("xml/views/group_channel_dynamic.xml");
        this->setCornerRadius(22);
        this->setHighlightCornerRadius(24);
        this->setHideHighlightBackground(true);  // it would cover the fill of the selected one
    }

    void setData(const std::string& name, const std::string& channelCount, bool selected) {
        title->setText(name);
        count->setText(channelCount);
        count->setVisibility(channelCount.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
        setSelected(selected);
    }

    void setSelected(bool selected) {
        auto theme = brls::Application::getTheme();
        title->setTextColor(theme[selected ? "color/on_tsvitch" : "brls/text"]);
        count->setTextColor(theme[selected ? "color/on_tsvitch" : "font/grey"]);
        this->setBackgroundColor(selected ? theme["color/tsvitch"] : nvgRGBA(0, 0, 0, 0));
    }

    void prepareForReuse() override { setData(" ", "", false); }
    void cacheForReuse() override {}

private:
    BRLS_BIND(brls::Label, title, "title");
    BRLS_BIND(brls::Label, count, "count");
};

static std::string groupLabel(const tsvitch::ChannelGroup& group) {
    if (group.kind == tsvitch::GroupKind::ALL) return "tsvitch/home/live/all"_i18n;
    if (group.kind == tsvitch::GroupKind::FAVORITES) return "tsvitch/tabs/favorites"_i18n;
    return group.name.empty() ? "tsvitch/home/live/no_group"_i18n : group.name;
}

class GroupDataSource : public RecyclingGridDataSource {
public:
    GroupDataSource(std::vector<tsvitch::ChannelGroup> groups, bool showCounts, std::function<void(size_t)> onSelected)
        : groups(std::move(groups)), showCounts(showCounts), onSelected(std::move(onSelected)) {}

    RecyclingGridItem* cellForRow(RecyclingGrid* recycler, size_t index) override {
        auto* cell = (GroupCell*)recycler->dequeueReusableCell("Cell");
        fillCell(cell, index);
        return cell;
    }

    void fillCell(GroupCell* cell, size_t index) const {
        const auto& group = groups[index];
        cell->setData(groupLabel(group), showCounts ? std::to_string(group.count) : "", index == selected);
    }

    // The categories follow the entries that are not in the playlist
    int firstCategory() const {
        int first = 0;
        for (const auto& group : groups) first += group.kind != tsvitch::GroupKind::CATEGORY;
        return first;
    }

    size_t getItemCount() override { return groups.size(); }

    void onItemSelected(RecyclingGrid*, size_t index) override {
        if (index < groups.size()) onSelected(index);
    }

    void clearData() override { groups.clear(); }

    std::vector<tsvitch::ChannelGroup> groups;
    size_t selected = 0;

private:
    bool showCounts;
    std::function<void(size_t)> onSelected;
};

HomeLive::HomeLive() {
    this->inflateFromXMLRes("xml/fragment/home_live.xml");
    recyclingGrid->registerCell("Cell", []() { return RecyclingGridItemLiveVideoCard::create(); });
    groupGrid->registerCell("Cell", []() { return new GroupCell(); });
    channelList->registerCell("Cell", []() { return RecyclingGridItemLiveVideoCard::createRow(); });
    preview->setOnExpand([this]() { this->expandPreview(); });

    auto onClick = [](brls::View* view, std::function<void()> action) {
        view->registerClickAction([action](brls::View*) {
            action();
            return true;
        });
        view->addGestureRecognizer(new brls::TapGestureRecognizer(view));
    };
    // The focused section is filled with the main colour
    auto fillOnFocus = [](CustomButton* button, const std::string& icon) {
        auto* image = dynamic_cast<SVGImage*>(button->getChildren()[0]);
        auto* label = dynamic_cast<brls::Label*>(button->getChildren()[1]);
        button->getFocusEvent()->subscribe([button, image, label, icon](bool focused) {
            auto theme = brls::Application::getTheme();
            button->setBackgroundColor(theme[focused ? "color/tsvitch" : "color/grey_1"]);
            label->setTextColor(theme[focused ? "color/on_tsvitch" : "brls/text"]);
            image->setImageFromSVGRes("svg/" + icon + (focused ? "-activate.svg" : ".svg"));
        });
    };
    fillOnFocus(hubLive, "ico-hub-live");
    fillOnFocus(hubMovies, "ico-hub-movies");
    fillOnFocus(hubSeries, "ico-hub-series");
    onClick(hubLive, [this]() { this->showChannels(tsvitch::CONTENT_LIVE); });
    onClick(hubMovies, [this]() { this->showChannels(tsvitch::CONTENT_MOVIE); });
    onClick(hubSeries, [this]() { this->showChannels(tsvitch::CONTENT_SERIES); });
    onClick(backButton, [this]() { this->goBack(); });
    onClick(refreshButton, [this]() { this->refresh(); });
    onClick(searchField, [this]() { this->search(); });

    m3u8Subscription   = OnM3U8UrlChanged.subscribe([this]() { this->onSourceChanged(); });
    modeSubscription   = OnIPTVModeChanged.subscribe([this]() { this->onSourceChanged(); });
    xtreamSubscription = OnXtreamChanged.subscribe([this](const XtreamData&) { this->onSourceChanged(); });
}

HomeLive::~HomeLive() {
    OnM3U8UrlChanged.unsubscribe(m3u8Subscription);
    OnIPTVModeChanged.unsubscribe(modeSubscription);
    OnXtreamChanged.unsubscribe(xtreamSubscription);
}

brls::View* HomeLive::create() { return new HomeLive(); }

void HomeLive::onShow() {
    tabShown = true;
    if (!ready) {
        ready = true;
        // Not in the constructor: the tab frame sets its own "back" action right after it
        this->registerAction("hints/back"_i18n, brls::BUTTON_B, [this](...) {
            this->goBack();
            return true;
        });
        this->registerAction("hints/search"_i18n, brls::BUTTON_Y, [this](...) {
            if (page != Page::HUB) this->search();
            return true;
        });
        this->registerAction("hints/toggle_favorite"_i18n, brls::BUTTON_X, [this](...) {
            this->toggleFavorite();
            return true;
        });
        this->registerAction("tsvitch/download/action"_i18n, brls::BUTTON_RT, [this](...) {
            auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(grid()->getFocusedItem());
            if (item) tsvitch::startChannelDownload(item->getChannel());
            return true;
        });
        onSourceChanged();
        return;
    }
    if (page == Page::HUB || loading) return;
    if (!tsvitch::isXtreamMode() && std::time(nullptr) - loadedAt > M3U_REFRESH_SECONDS) {
        load(false);
        return;
    }
    // Favorites may have changed in another tab
    for (auto* view : grid()->getGridItems())
        if (auto* card = dynamic_cast<RecyclingGridItemLiveVideoCard*>(view))
            card->setFavoriteIcon(FavoriteManager::get()->isFavorite(card->getChannel().url));
    updateGroupCounts();
}

void HomeLive::onHide() {
    tabShown = false;
    preview->stop();
}

void HomeLive::onSourceChanged() {
    if (!ready) return;
    preview->stop();
    beginRequest();
    channels.clear();
    selectedGroup.clear();
    episodes.clear();
    if (tsvitch::isXtreamMode()) {
        showHub();
    } else {
        showChannels(tsvitch::CONTENT_LIVE);
    }
}

int HomeLive::beginRequest() {
    loading = false;
    return ++*requestId;
}

// Also false when the page was destroyed in the meantime
bool HomeLive::isCurrent(const std::weak_ptr<int>& request, int id) {
    auto current = request.lock();
    return current && *current == id;
}

// Search, favorites and downloads have no meaning in the page that only offers the three sections
void HomeLive::setChannelActions(bool available) {
    for (auto button : {brls::BUTTON_Y, brls::BUTTON_X, brls::BUTTON_RT}) this->setActionAvailable(button, available);
}

void HomeLive::showHub() {
    beginRequest();
    page      = Page::HUB;
    searching = false;
    setLiveLayout(false);
    for (brls::View* view : std::initializer_list<brls::View*>{leftColumn, recyclingGrid, searchField, refreshButton})
        view->setVisibility(brls::Visibility::GONE);
    contentHub->setVisibility(brls::Visibility::VISIBLE);
    // Borealis can still give the focus to the visible children of a hidden box
    for (brls::View* button : std::initializer_list<brls::View*>{hubLive, hubMovies, hubSeries})
        button->setVisibility(brls::Visibility::VISIBLE);
    backButton->setVisibility(brls::Visibility::GONE);
    groupGrid->setVisibility(brls::Visibility::GONE);
    setChannelActions(false);

    // Take the focus only if it was inside this page
    for (brls::View* view = brls::Application::getCurrentFocus(); view; view = view->getParent()) {
        if (view != this) continue;
        brls::Application::giveFocus(contentType == tsvitch::CONTENT_MOVIE    ? hubMovies
                                     : contentType == tsvitch::CONTENT_SERIES ? hubSeries
                                                                              : hubLive);
        break;
    }
}

void HomeLive::showChannels(int type) {
    const bool fromHub = page == Page::HUB;
    beginRequest();
    page        = Page::CHANNELS;
    contentType = type;
    searching   = false;

    contentHub->setVisibility(brls::Visibility::GONE);
    for (brls::View* button : std::initializer_list<brls::View*>{hubLive, hubMovies, hubSeries})
        button->setVisibility(brls::Visibility::GONE);
    setChannelActions(true);
    for (brls::View* view : std::initializer_list<brls::View*>{leftColumn, recyclingGrid, searchField, refreshButton})
        view->setVisibility(brls::Visibility::VISIBLE);
    setLiveLayout(type == tsvitch::CONTENT_LIVE);
    updateLabels();
    if (fromHub && tsvitch::isXtreamMode()) brls::Application::giveFocus(backButton);

    if (channels.count(type)) {
        showItems();
        resumeLastChannel();
    } else {
        load(false);
    }
}

void HomeLive::load(bool forceRefresh) {
    const int id   = beginRequest();
    const int type = contentType;
    loading        = true;
    searching      = false;
    groupGrid->setVisibility(brls::Visibility::INVISIBLE);
    setListOpen(true);
    grid()->showSkeleton();

    std::weak_ptr<int> request = requestId;
    tsvitch::fetchPlaylist(
        type, forceRefresh,
        [this, request, id, type](tsvitch::Playlist playlist) {
            if (!isCurrent(request, id)) return;
            loading  = false;
            loadedAt = std::time(nullptr);
            tsvitch::setGuide(playlist);
            channels[type] = std::move(playlist.channels);
            this->showItems();
            this->resumeLastChannel();
        },
        [this, request, id](const std::string& message) {
            if (!isCurrent(request, id)) return;
            this->showError(message);
        });
}

void HomeLive::openSeries(const tsvitch::LiveM3u8& item, bool forceRefresh) {
    const tsvitch::LiveM3u8 selected = item;  // it may belong to a list that is replaced below
    const int id                     = beginRequest();
    if (!forceRefresh && page == Page::EPISODES) return;
    page      = Page::EPISODES;
    series    = selected;
    searching = false;
    loading   = true;
    episodes.clear();
    updateLabels();
    brls::Application::giveFocus(backButton);
    grid()->showSkeleton();
    groupGrid->setVisibility(brls::Visibility::INVISIBLE);

    std::weak_ptr<int> request = requestId;
    tsvitch::fetchEpisodes(
        selected,
        [this, request, id](tsvitch::SeasonList seasons) {
            if (!isCurrent(request, id)) return;
            loading = false;
            for (auto& season : seasons)
                episodes.insert(episodes.end(), season.second.begin(), season.second.end());
            this->showItems();
        },
        [this, request, id](const std::string& message) {
            if (!isCurrent(request, id)) return;
            this->showError(message);
        });
}

void HomeLive::showError(const std::string& message) {
    loading = false;
    groupGrid->setVisibility(brls::Visibility::INVISIBLE);
    setListOpen(true);
    grid()->setError(message);
}

const tsvitch::LiveM3u8ListResult& HomeLive::items() const {
    static const tsvitch::LiveM3u8ListResult none;
    if (page == Page::EPISODES) return episodes;
    auto it = channels.find(contentType);
    return it == channels.end() ? none : it->second;
}

void HomeLive::showItems() {
    std::vector<std::string> categories;
    std::set<std::string> known;
    for (const auto& item : items())
        if (known.insert(item.groupTitle).second) categories.push_back(item.groupTitle);

    if (categories.empty()) {
        groupGrid->setVisibility(brls::Visibility::INVISIBLE);
        setListOpen(true);
        grid()->setEmpty(page == Page::EPISODES ? "tsvitch/xtream/series/empty"_i18n
                                                       : "tsvitch/home/live/empty"_i18n);
        return;
    }

    if (page != Page::EPISODES) {  // seasons are already in the right order
        std::sort(categories.begin(), categories.end(), [](const std::string& a, const std::string& b) {
            return a.empty() != b.empty() ? b.empty() : a < b;  // channels without a group at the end
        });
        ProgramConfig::instance().addKnownCategories(categories);
    }

    const auto groups = buildGroups(categories);
    auto* source = new GroupDataSource(groups, isLiveLayout(), [this](size_t index) { this->selectGroup(index); });
    size_t selected = 0;
    if (page != Page::EPISODES) {
        auto saved = selectedGroup.find(contentType);
        if (saved != selectedGroup.end()) {
            selected = saved->second;
        } else if (!tsvitch::isXtreamMode()) {
            // The setting counts from the first category
            const int first = source->firstCategory();
            selected        = std::max(
                0, first + ProgramConfig::instance().getSettingItem(SettingItem::GROUP_SELECTED_INDEX, -first));
        }
        if (selected >= groups.size()) selected = 0;
        // Do not ask for the PIN without the user having chosen the category
        for (size_t i = 0; i < groups.size() && isLocked(groups[selected]); i++) selected = i;
    }

    groupGrid->setVisibility(groups.size() > 1 ? brls::Visibility::VISIBLE : brls::Visibility::INVISIBLE);
    setListOpen(groups.size() == 1);
    groupGrid->setDefaultCellFocus(selected);
    groupGrid->setDataSource(source);
    selectGroup(selected, !isLiveLayout() || listOpen);

    // The focus waited on "back" while loading: there, pressing A again would leave the page
    if (brls::Application::getCurrentFocus() == backButton.getView() && !items().empty())
        brls::Application::giveFocus(groups.size() > 1 ? groupGrid.getView() : static_cast<brls::View*>(grid()));
}

void HomeLive::selectGroup(size_t index, bool open) {
    auto* source = dynamic_cast<GroupDataSource*>(groupGrid->getDataSource());
    if (!source || index >= source->groups.size()) return;
    source->selected = index;
    for (auto* view : groupGrid->getGridItems())
        if (auto* cell = dynamic_cast<GroupCell*>(view)) cell->setSelected(cell->getIndex() == index);

    if (page == Page::CHANNELS) {
        selectedGroup[contentType] = index;
        if (!tsvitch::isXtreamMode())
            ProgramConfig::instance().setSettingItem(SettingItem::GROUP_SELECTED_INDEX,
                                                     static_cast<int>(index) - source->firstCategory());
    }
    // A copy: the counts may be updated while it is being opened
    const auto group = source->groups[index];
    if (open) showGroup(group);
}

std::vector<tsvitch::ChannelGroup> HomeLive::buildGroups(const std::vector<std::string>& categories) const {
    // With a single category its channels are shown at once
    if (isLiveLayout() && categories.size() > 1)
        return tsvitch::liveGroups(items(), categories, FavoriteManager::get()->getFavorites(),
                                   [this](const std::string& category) { return this->isLocked(category); });
    std::vector<tsvitch::ChannelGroup> groups;
    for (const auto& category : categories) groups.push_back({tsvitch::GroupKind::CATEGORY, category, 0});
    return groups;
}

void HomeLive::updateGroupCounts() {
    auto* source = dynamic_cast<GroupDataSource*>(groupGrid->getDataSource());
    if (!source || !isLiveLayout() || loading) return;
    std::vector<std::string> categories;
    for (const auto& group : source->groups)
        if (group.kind == tsvitch::GroupKind::CATEGORY) categories.push_back(group.name);
    source->groups = buildGroups(categories);
    for (auto* view : groupGrid->getGridItems()) {
        auto* cell = dynamic_cast<GroupCell*>(view);
        if (cell && cell->getIndex() < source->groups.size()) source->fillCell(cell, cell->getIndex());
    }
}

bool HomeLive::isLocked(const std::string& category) const {
    return page != Page::EPISODES && !unlockedGroups.count(category) &&
           ProgramConfig::instance().isCategoryLocked(category);
}

bool HomeLive::isLocked(const tsvitch::ChannelGroup& group) const {
    return group.kind == tsvitch::GroupKind::CATEGORY && isLocked(group.name);
}

void HomeLive::showGroup(const tsvitch::ChannelGroup& group) {
    if (isLocked(group)) {
        if (!isLiveLayout() || listOpen) grid()->setEmpty("tsvitch/parental/locked"_i18n);
        // Not while a list is being shown at startup, when nobody asked for this category
        if (groupGrid->getFocusedItem()) askPin(group);
        return;
    }
    auto result = tsvitch::channelsOfGroup(items(), group, FavoriteManager::get()->getFavorites(),
                                           [this](const std::string& category) { return this->isLocked(category); });
    if (result.empty()) {
        brls::Application::notify(group.kind == tsvitch::GroupKind::FAVORITES ? "tsvitch/tabs/no_favorites"_i18n
                                                                              : "tsvitch/home/live/not_found"_i18n);
        return;
    }
    if (!isLiveLayout()) {
        showCards(std::move(result));
        return;
    }
    // Moves the focus with the list, unless it is being filled while the user is elsewhere
    const bool focus = groupGrid->getFocusedItem() != nullptr;
    size_t position  = 0;
    for (size_t i = 0; i < result.size(); i++)
        if (preview->isShowing(result[i])) position = i;
    setListOpen(true);
    channelList->setDefaultCellFocus(position);
    showCards(std::move(result));
    if (focus) brls::Application::giveFocus(channelList);
}

void HomeLive::showCards(tsvitch::LiveM3u8ListResult result) {
    grid()->setDataSource(
        new ChannelDataSource(std::move(result), [this](const tsvitch::LiveM3u8ListResult& list, size_t index) {
            const auto& item = list[index];
            if (tsvitch::isXtreamSeriesPlaceholder(item.url)) {
                this->openSeries(item, false);
                return;
            }
            if (isLiveLayout() && tsvitch::isLiveStream(item)) {
                this->previewChannel(list, index);
                return;
            }
            // Adult content is not added to the history
            const auto& group = page == Page::EPISODES ? series.groupTitle : item.groupTitle;
            if (!ProgramConfig::instance().isAdultCategory(group)) HistoryManager::get()->add(item);
            preview->stop();
            Intent::openLive(list, index, nullptr);
        }));
}

void HomeLive::setLiveLayout(bool enabled) {
    if (!enabled) preview->stop();
    preview->setVisibility(enabled ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (enabled) recyclingGrid->setVisibility(brls::Visibility::GONE);
    channelList->setVisibility(brls::Visibility::GONE);
    leftColumn->setWidth(enabled ? LIVE_LIST_WIDTH : CATEGORIES_WIDTH);
    backButton->setWidth((enabled ? LIVE_LIST_WIDTH : CATEGORIES_WIDTH) - 20);
    listOpen = false;
}

bool HomeLive::isLiveLayout() const { return page == Page::CHANNELS && contentType == tsvitch::CONTENT_LIVE; }

RecyclingGrid* HomeLive::grid() {
    return static_cast<RecyclingGrid*>(isLiveLayout() ? channelList.getView() : recyclingGrid.getView());
}

void HomeLive::setListOpen(bool open) {
    if (!isLiveLayout()) return;
    listOpen = open;
    channelList->setVisibility(open ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    groupGrid->setVisibility(open ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    updateLabels();
}

void HomeLive::previewChannel(const tsvitch::LiveM3u8ListResult& list, size_t index) {
    const bool expand = preview->isShowing(list[index]);
    previewList       = list;
    previewIndex      = index;
    if (expand) {
        expandPreview();
        return;
    }
    if (!ProgramConfig::instance().isAdultCategory(list[index].groupTitle)) HistoryManager::get()->add(list[index]);
    preview->play(list[index]);
}

bool HomeLive::isOnScreen() {
    const auto activities = brls::Application::getActivitiesStack();
    return tabShown && !activities.empty() && activities.back() == this->getParentActivity();
}

void HomeLive::resumeLastChannel() {
    if (!isLiveLayout() || !preview->isEmpty() || !isOnScreen()) return;
    const auto* last = tsvitch::lastWatched(
        HistoryManager::get()->recent(), items(), [this](const tsvitch::LiveM3u8& channel) {
            return !tsvitch::isLiveStream(channel) || this->isLocked(channel.groupTitle) ||
                   ProgramConfig::instance().isAdultCategory(channel.groupTitle);
        });
    if (!last) return;
    previewList.clear();
    for (const auto& item : items()) {
        if (item.groupTitle != last->groupTitle) continue;
        if (item.url == last->url) previewIndex = previewList.size();
        previewList.push_back(item);
    }
    preview->play(*last);
}

void HomeLive::expandPreview() {
    if (previewIndex >= previewList.size() || !preview->isShowing(previewList[previewIndex])) return;
    std::weak_ptr<int> alive = requestId;
    Intent::expandLive(previewList, previewIndex, [this, alive](const tsvitch::LiveM3u8& channel, bool playing) {
        if (alive.expired()) return;
        if (!tsvitch::isLiveStream(channel)) {
            preview->stop();
            return;
        }
        auto* focused = dynamic_cast<RecyclingGridItemLiveVideoCard*>(grid()->getFocusedItem());
        const bool follow = focused && focused->getChannel().url == previewList[previewIndex].url &&
                            previewList[previewIndex].url != channel.url;
        for (size_t i = 0; i < previewList.size(); i++)
            if (previewList[i].url == channel.url) previewIndex = i;
        if (follow) {
            channelList->selectRowAt(previewIndex, false);
            brls::Application::giveFocus(channelList);
        }
        preview->resume(channel, playing);
    });
}

void HomeLive::askPin(const tsvitch::ChannelGroup& group) {
    brls::Application::getImeManager()->openForText(
        [this, group](const std::string& text) {
            if (text != ProgramConfig::instance().getParentalPin()) {
                brls::Application::notify("tsvitch/parental/wrong_pin"_i18n);
                return;
            }
            unlockedGroups.insert(group.name);
            this->updateGroupCounts();
            this->showGroup(group);
        },
        "tsvitch/parental/enter_pin"_i18n, "", 8, "", 0);
}

void HomeLive::toggleFavorite() {
    auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(grid()->getFocusedItem());
    if (!item) return;
    FavoriteManager::get()->toggle(item->getChannel());
    item->setFavoriteIcon(FavoriteManager::get()->isFavorite(item->getChannel().url));
}

void HomeLive::search() {
    if (items().empty()) return;
    brls::Application::getImeManager()->openForText([this](const std::string& text) { this->filter(text); },
                                                    searchLabel->getFullText(), "", 32, "", 0);
}

static std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}

void HomeLive::filter(const std::string& key) {
    if (key.empty() || items().empty()) return;
    const std::string wanted = toLower(key);
    std::map<std::string, bool> locked;
    tsvitch::LiveM3u8ListResult result;
    for (const auto& item : items()) {
        if (toLower(item.title).find(wanted) == std::string::npos &&
            toLower(item.groupTitle).find(wanted) == std::string::npos)
            continue;
        auto it = locked.find(item.groupTitle);
        if (it == locked.end()) it = locked.emplace(item.groupTitle, isLocked(item.groupTitle)).first;
        if (!it->second) result.push_back(item);
    }
    searching = true;
    groupGrid->setVisibility(brls::Visibility::INVISIBLE);
    setListOpen(true);
    channelList->setDefaultCellFocus(0);
    if (result.empty()) {
        brls::Application::giveFocus(searchField);
        grid()->setEmpty("tsvitch/home/live/not_found"_i18n);
    } else {
        showCards(std::move(result));
        brls::Application::giveFocus(grid());
    }
}

void HomeLive::cancelSearch() {
    searching = false;
    showItems();
    if (isLiveLayout()) brls::Application::giveFocus(listOpen ? channelList.getView() : groupGrid.getView());
}

void HomeLive::refresh() {
    if (page == Page::EPISODES) {
        openSeries(series, true);
    } else {
        load(true);
    }
}

void HomeLive::updateLabels() {
    const char* names[] = {"live", "movies", "series"};
    const std::string kind(names[std::clamp(contentType, 0, 2)]);
    const std::string noun = brls::getStr("tsvitch/xtream/noun/" + (page == Page::EPISODES ? "episodes" : kind));
    // Some languages write what to search before the verb: "{} suchen"
    std::string search = "tsvitch/xtream/action/search"_i18n;
    if (auto pos = search.find("{}"); pos != std::string::npos)
        search.replace(pos, 2, noun);
    else
        search += " " + noun;
    searchLabel->setText(search);
    refreshLabel->setText("tsvitch/xtream/action/refresh"_i18n);
    // In the live list "back" returns to the categories
    auto* groups          = dynamic_cast<GroupDataSource*>(groupGrid->getDataSource());
    const bool inCategory = isLiveLayout() && listOpen && !loading && !searching && groups && groups->groups.size() > 1;
    std::string place     = page == Page::EPISODES ? series.title : brls::getStr("tsvitch/xtream/content/" + kind);
    if (inCategory) place = groupLabel(groups->groups[groups->selected]);
    backLabel->setText(place);
    backButton->setVisibility(tsvitch::isXtreamMode() || inCategory ? brls::Visibility::VISIBLE
                                                                    : brls::Visibility::GONE);
}

void HomeLive::goBack() {
    auto* groups = dynamic_cast<GroupDataSource*>(groupGrid->getDataSource());  // none before the first load
    if (searching) {
        cancelSearch();
    } else if (page == Page::EPISODES) {
        brls::Application::giveFocus(backButton);
        showChannels(tsvitch::CONTENT_SERIES);
    } else if (groups && isLiveLayout() && listOpen && !loading && groups->groups.size() > 1) {
        updateGroupCounts();
        setListOpen(false);
        groupGrid->selectRowAt(groups->selected, false);
        brls::Application::giveFocus(groupGrid);
    } else if (page == Page::CHANNELS && tsvitch::isXtreamMode()) {
        showHub();
    } else {
        confirmExit();
    }
}

void HomeLive::confirmExit() {
    const bool downloading = DownloadManager::instance().hasActiveDownloads();
    auto* dialog = new brls::Dialog(downloading ? "tsvitch/download/exit_warning"_i18n : "hints/exit_hint"_i18n);
    dialog->addButton("hints/cancel"_i18n, []() {});
    dialog->addButton("hints/ok"_i18n, []() { brls::Application::quit(); });
    dialog->open();
}
