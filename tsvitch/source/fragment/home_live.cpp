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
#include "view/svg_image.hpp"

using namespace brls::literals;

// A M3U playlist often holds links that expire: it is loaded again when the tab is shown after this time
static constexpr long long M3U_REFRESH_SECONDS = 15 * 60;

class GroupCell : public RecyclingGridItem {
public:
    GroupCell() {
        this->inflateFromXMLRes("xml/views/group_channel_dynamic.xml");
        this->setCornerRadius(22);
        this->setHighlightCornerRadius(24);
        this->setHideHighlightBackground(true);  // it would cover the fill of the selected one
    }

    void setData(const std::string& name, bool selected) {
        title->setText(name.empty() ? "tsvitch/home/live/no_group"_i18n : name);
        setSelected(selected);
    }

    void setSelected(bool selected) {
        auto theme = brls::Application::getTheme();
        title->setTextColor(theme[selected ? "color/on_tsvitch" : "brls/text"]);
        this->setBackgroundColor(selected ? theme["color/tsvitch"] : nvgRGBA(0, 0, 0, 0));
    }

    void prepareForReuse() override { setData(" ", false); }
    void cacheForReuse() override {}

private:
    BRLS_BIND(brls::Label, title, "title");
};

class GroupDataSource : public RecyclingGridDataSource {
public:
    GroupDataSource(std::vector<std::string> names, std::function<void(size_t)> onSelected)
        : names(std::move(names)), onSelected(std::move(onSelected)) {}

    RecyclingGridItem* cellForRow(RecyclingGrid* recycler, size_t index) override {
        auto* cell = (GroupCell*)recycler->dequeueReusableCell("Cell");
        cell->setData(names[index], index == selected);
        return cell;
    }

    size_t getItemCount() override { return names.size(); }

    void onItemSelected(RecyclingGrid*, size_t index) override {
        if (index < names.size()) onSelected(index);
    }

    void clearData() override { names.clear(); }

    std::vector<std::string> names;
    size_t selected = 0;

private:
    std::function<void(size_t)> onSelected;
};

HomeLive::HomeLive() {
    this->inflateFromXMLRes("xml/fragment/home_live.xml");
    recyclingGrid->registerCell("Cell", []() { return RecyclingGridItemLiveVideoCard::create(); });
    groupGrid->registerCell("Cell", []() { return new GroupCell(); });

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
            auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(recyclingGrid->getFocusedItem());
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
    for (auto* view : recyclingGrid->getGridItems())
        if (auto* card = dynamic_cast<RecyclingGridItemLiveVideoCard*>(view))
            card->setFavoriteIcon(FavoriteManager::get()->isFavorite(card->getChannel().url));
}

void HomeLive::onSourceChanged() {
    if (!ready) return;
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
    updateLabels();
    if (fromHub && tsvitch::isXtreamMode()) brls::Application::giveFocus(backButton);

    if (channels.count(type)) {
        showItems();
    } else {
        load(false);
    }
}

void HomeLive::load(bool forceRefresh) {
    const int id   = beginRequest();
    const int type = contentType;
    loading        = true;
    searching      = false;
    recyclingGrid->showSkeleton();
    groupGrid->setVisibility(brls::Visibility::INVISIBLE);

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
    recyclingGrid->showSkeleton();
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
    recyclingGrid->setError(message);
}

const tsvitch::LiveM3u8ListResult& HomeLive::items() const {
    static const tsvitch::LiveM3u8ListResult none;
    if (page == Page::EPISODES) return episodes;
    auto it = channels.find(contentType);
    return it == channels.end() ? none : it->second;
}

void HomeLive::showItems() {
    std::vector<std::string> groups;
    std::set<std::string> known;
    for (const auto& item : items())
        if (known.insert(item.groupTitle).second) groups.push_back(item.groupTitle);

    if (groups.empty()) {
        groupGrid->setVisibility(brls::Visibility::INVISIBLE);
        recyclingGrid->setEmpty(page == Page::EPISODES ? "tsvitch/xtream/series/empty"_i18n
                                                       : "tsvitch/home/live/empty"_i18n);
        return;
    }

    size_t selected = 0;
    if (page != Page::EPISODES) {  // seasons are already in the right order
        std::sort(groups.begin(), groups.end(), [](const std::string& a, const std::string& b) {
            return a.empty() != b.empty() ? b.empty() : a < b;  // channels without a group at the end
        });
        ProgramConfig::instance().addKnownCategories(groups);

        auto saved = selectedGroup.find(contentType);
        if (saved != selectedGroup.end()) {
            selected = saved->second;
        } else if (!tsvitch::isXtreamMode()) {
            selected = std::max(0, ProgramConfig::instance().getSettingItem(SettingItem::GROUP_SELECTED_INDEX, 0));
        }
        if (selected >= groups.size()) selected = 0;
        // Do not ask for the PIN without the user having chosen the category
        for (size_t i = 0; i < groups.size() && isLocked(groups[selected]); i++) selected = i;
    }

    groupGrid->setVisibility(groups.size() > 1 ? brls::Visibility::VISIBLE : brls::Visibility::INVISIBLE);
    groupGrid->setDefaultCellFocus(selected);
    groupGrid->setDataSource(new GroupDataSource(groups, [this](size_t index) { this->selectGroup(index); }));
    selectGroup(selected);

    // The focus waited on "back" while loading: there, pressing A again would leave the page
    if (brls::Application::getCurrentFocus() == backButton.getView() && !items().empty())
        brls::Application::giveFocus(groups.size() > 1 ? groupGrid.getView() : recyclingGrid.getView());
}

void HomeLive::selectGroup(size_t index) {
    auto* source = dynamic_cast<GroupDataSource*>(groupGrid->getDataSource());
    if (!source || index >= source->names.size()) return;
    source->selected = index;
    for (auto* view : groupGrid->getGridItems())
        if (auto* cell = dynamic_cast<GroupCell*>(view)) cell->setSelected(cell->getIndex() == index);

    if (page == Page::CHANNELS) {
        selectedGroup[contentType] = index;
        if (!tsvitch::isXtreamMode())
            ProgramConfig::instance().setSettingItem(SettingItem::GROUP_SELECTED_INDEX, static_cast<int>(index));
    }
    showGroup(source->names[index]);
}

bool HomeLive::isLocked(const std::string& group) const {
    return page != Page::EPISODES && !unlockedGroups.count(group) &&
           ProgramConfig::instance().isCategoryLocked(group);
}

void HomeLive::showGroup(const std::string& group) {
    if (isLocked(group)) {
        recyclingGrid->setEmpty("tsvitch/parental/locked"_i18n);
        // Not while a list is being shown at startup, when nobody asked for this category
        if (groupGrid->getFocusedItem()) askPin(group);
        return;
    }
    tsvitch::LiveM3u8ListResult result;
    for (const auto& item : items())
        if (item.groupTitle == group) result.push_back(item);
    showCards(std::move(result));
}

void HomeLive::showCards(tsvitch::LiveM3u8ListResult result) {
    recyclingGrid->setDataSource(
        new ChannelDataSource(std::move(result), [this](const tsvitch::LiveM3u8ListResult& list, size_t index) {
            const auto& item = list[index];
            if (tsvitch::isXtreamSeriesPlaceholder(item.url)) {
                this->openSeries(item, false);
                return;
            }
            // Adult content is not added to the history
            const auto& group = page == Page::EPISODES ? series.groupTitle : item.groupTitle;
            if (!ProgramConfig::instance().isAdultCategory(group)) HistoryManager::get()->add(item);
            Intent::openLive(list, index, nullptr);
        }));
}

void HomeLive::askPin(const std::string& group) {
    brls::Application::getImeManager()->openForText(
        [this, group](const std::string& text) {
            if (text != ProgramConfig::instance().getParentalPin()) {
                brls::Application::notify("tsvitch/parental/wrong_pin"_i18n);
                return;
            }
            unlockedGroups.insert(group);
            this->showGroup(group);
        },
        "tsvitch/parental/enter_pin"_i18n, "", 8, "", 0);
}

void HomeLive::toggleFavorite() {
    auto* item = dynamic_cast<RecyclingGridItemLiveVideoCard*>(recyclingGrid->getFocusedItem());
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
    if (result.empty()) {
        brls::Application::giveFocus(searchField);
        recyclingGrid->setEmpty("tsvitch/home/live/not_found"_i18n);
    } else {
        showCards(std::move(result));
        brls::Application::giveFocus(recyclingGrid);
    }
}

void HomeLive::cancelSearch() {
    searching = false;
    showItems();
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
    if (auto place = search.find("{}"); place != std::string::npos)
        search.replace(place, 2, noun);
    else
        search += " " + noun;
    searchLabel->setText(search);
    refreshLabel->setText("tsvitch/xtream/action/refresh"_i18n);
    backLabel->setText(page == Page::EPISODES ? series.title : brls::getStr("tsvitch/xtream/content/" + kind));
    backButton->setVisibility(tsvitch::isXtreamMode() ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
}

void HomeLive::goBack() {
    if (searching) {
        cancelSearch();
    } else if (page == Page::EPISODES) {
        brls::Application::giveFocus(backButton);
        showChannels(tsvitch::CONTENT_SERIES);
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
