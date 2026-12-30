#include "activity/vod_detail_activity.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/touch/tap_gesture.hpp>
#include <fmt/format.h>

#include <unordered_set>

#include "api/playlist_client.hpp"
#include "api/tmdb.hpp"
#include "core/Catalog.hpp"
#include "core/TmdbStore.hpp"
#include "core/FavoriteManager.hpp"
#include "core/HistoryManager.hpp"
#include "utils/discover.hpp"
#include "view/discover_views.hpp"
#include "fragment/home_live.hpp"
#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"
#include "utils/download_helper.hpp"
#include "utils/image_helper.hpp"
#include "utils/playback_position_manager.hpp"
#include "utils/stream_helper.hpp"
#include "utils/watched_manager.hpp"
#include <borealis/views/dialog.hpp>

#include "view/custom_button.hpp"
#include "view/expandable_box.hpp"
#include "view/recycling_grid.hpp"
#include "view/svg_image.hpp"
#include "view/text_box.hpp"
#include "view/video_card.hpp"

using namespace brls::literals;

// The lists of a series need the room that a movie gives to its cover and its plot
static constexpr float SERIES_COVER_WIDTH  = 140;
static constexpr float SERIES_COVER_HEIGHT = 210;
static constexpr size_t SERIES_PLOT_ROWS   = 2;

static const std::string FACT_SEPARATOR = "  •  ";

static std::string joinFacts(std::initializer_list<std::string> facts) {
    std::string text;
    for (const auto& fact : facts) {
        if (fact.empty()) continue;
        if (!text.empty()) text += FACT_SEPARATOR;
        text += fact;
    }
    return text;
}

class EpisodeCell : public RecyclingGridItemLiveVideoCard {
public:
    EpisodeCell() : RecyclingGridItemLiveVideoCard("xml/views/episode_row.xml") {}

    void setEpisode(const tsvitch::LiveM3u8& episode, const std::string& duration) {
        this->setChannel(episode);
        episodeUrl = episode.url;
        const std::string number = episode.chno.empty() ? "" : "tsvitch/xtream/details/episode"_i18n + " " + episode.chno;
        info->setText(joinFacts({number, duration}));
        this->refreshWatched();
    }

    void refreshWatched() {
        watchedIcon->setVisibility(tsvitch::WatchedManager::isWatched(episodeUrl) ? brls::Visibility::VISIBLE
                                                                                  : brls::Visibility::GONE);
    }

    const std::string& getUrl() const { return episodeUrl; }

private:
    std::string episodeUrl;
    BRLS_BIND(brls::Label, info, "episode/info");
    BRLS_BIND(SVGImage, watchedIcon, "episode/watched");
};

class SeasonDataSource : public RecyclingGridDataSource {
public:
    SeasonDataSource(const tsvitch::SeasonList& seasons, std::function<void(size_t)> onSelected)
        : onSelected(std::move(onSelected)) {
        for (const auto& season : seasons) rows.emplace_back(season.first, std::to_string(season.second.size()));
    }

    RecyclingGridItem* cellForRow(RecyclingGrid* recycler, size_t index) override {
        auto* cell = (GroupCell*)recycler->dequeueReusableCell("Cell");
        cell->setData(rows[index].first, rows[index].second, index == selected);
        return cell;
    }

    size_t getItemCount() override { return rows.size(); }

    void onItemSelected(RecyclingGrid*, size_t index) override {
        if (index < rows.size()) onSelected(index);
    }

    void clearData() override { rows.clear(); }

    size_t selected = 0;

private:
    std::vector<std::pair<std::string, std::string>> rows;  // name, number of episodes
    std::function<void(size_t)> onSelected;
};

class EpisodeDataSource : public RecyclingGridDataSource {
public:
    EpisodeDataSource(tsvitch::LiveM3u8ListResult episodes, std::map<std::string, std::string> durations,
                      std::function<void(size_t)> onSelected)
        : episodes(std::move(episodes)), durations(std::move(durations)), onSelected(std::move(onSelected)) {}

    RecyclingGridItem* cellForRow(RecyclingGrid* recycler, size_t index) override {
        auto* cell          = (EpisodeCell*)recycler->dequeueReusableCell("Cell");
        const auto duration = durations.find(episodes[index].id);
        cell->setEpisode(episodes[index], duration == durations.end() ? "" : duration->second);
        return cell;
    }

    size_t getItemCount() override { return episodes.size(); }

    void onItemSelected(RecyclingGrid*, size_t index) override {
        if (index < episodes.size()) onSelected(index);
    }

    void clearData() override { episodes.clear(); }

private:
    tsvitch::LiveM3u8ListResult episodes;
    std::map<std::string, std::string> durations;
    std::function<void(size_t)> onSelected;
};

VodDetailActivity::VodDetailActivity(tsvitch::LiveM3u8 item, std::function<void()> onClose)
    : item(std::move(item)), onCloseCallback(std::move(onClose)) {}

VodDetailActivity::~VodDetailActivity() {
    *alive = false;
    ImageHelper::clear(cover);
    if (onCloseCallback) onCloseCallback();
}

bool VodDetailActivity::isSeries() const { return tsvitch::isXtreamSeriesPlaceholder(item.url); }

void VodDetailActivity::onContentAvailable() {
    setupLayout();
    setupButtons();
    setupActions();
    title->setText(item.title);
    if (!item.logo.empty()) ImageHelper::with(cover)->load(item.logo);
    showDetails({});
    updateFavorites();
    updateRestartButton();
    if (isSeries()) {
        loadSeries();
    } else {
        loadMovie();
    }
}

// The player can change the favorites
void VodDetailActivity::onResume() {
    Activity::onResume();
    updateFavorites();
    updateRestartButton();
    updateWatchedIcons();
}

void VodDetailActivity::setupLayout() {
    if (!isSeries()) {
        refreshButton->setVisibility(brls::Visibility::GONE);
        episodesBox->setVisibility(brls::Visibility::GONE);
        downloadButton->setVisibility(brls::Visibility::VISIBLE);
        return;
    }
    playButton->setVisibility(brls::Visibility::GONE);
    // The episodes are downloaded one by one from their cells, so the series itself has no download button
    downloadButton->setVisibility(brls::Visibility::GONE);
    restartButton->setVisibility(brls::Visibility::GONE);
    cover->setDimensions(SERIES_COVER_WIDTH, SERIES_COVER_HEIGHT);
    plot->setMaxRows(SERIES_PLOT_ROWS);
    seasonGrid->registerCell("Cell", []() { return new GroupCell(); });
    episodeGrid->registerCell("Cell", []() { return new EpisodeCell(); });
}

// A movie shows "Start over" only once it has somewhere to start over from
void VodDetailActivity::updateRestartButton() {
    if (isSeries()) return;
    bool resumable = tsvitch::PlaybackPositionManager::getPosition(item.url) > 0;
    restartButton->setVisibility(resumable ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
}

void VodDetailActivity::restart() {
    tsvitch::PlaybackPositionManager::clearPosition(item.url);
    this->play({item}, 0);
}

void VodDetailActivity::downloadFocused() { tsvitch::startChannelDownload(this->focusedItem()); }

void VodDetailActivity::setupButtons() {
    // The focused button is filled with the main colour
    auto setup = [](CustomButton* button, const std::string& icon, const std::string& focusedIcon,
                    std::function<void()> action) {
        if (!button) return;
        const auto& children = button->getChildren();
        auto* image = children.size() > 0 ? dynamic_cast<SVGImage*>(children[0]) : nullptr;
        auto* label = children.size() > 1 ? dynamic_cast<brls::Label*>(children[1]) : nullptr;
        if (!image || !label) return;
        button->getFocusEvent()->subscribe([=](bool focused) {
            auto theme = brls::Application::getTheme();
            button->setBackgroundColor(theme[focused ? "color/tsvitch" : "color/grey_1"]);
            label->setTextColor(theme[focused ? "color/on_tsvitch" : "brls/text"]);
            image->setImageFromSVGRes("svg/" + (focused ? focusedIcon : icon));
        });
        button->registerClickAction([action](brls::View*) {
            action();
            return true;
        });
        button->addGestureRecognizer(new brls::TapGestureRecognizer(button));
    };
    setup(playButton, "ico-play.svg", "ico-play-activate.svg", [this]() { this->play({item}, 0); });
    setup(trailerButton, "ico-trailer.svg", "ico-trailer-activate.svg", [this]() { this->openTrailer(); });
    setup(restartButton, "ico-restart.svg", "ico-restart-activate.svg", [this]() { this->restart(); });
    setup(downloadButton, "ico-downloads.svg", "ico-downloads-activate.svg", [this]() { this->downloadFocused(); });
    setup(favoriteButton, "ico-favorites.svg", "ico-favorites-activate.svg", [this]() {
        FavoriteManager::get()->toggle(item);
        this->updateFavorites();
    });
    refreshButton->registerClickAction([this](brls::View*) {
        this->loadSeries();
        return true;
    });
    refreshButton->addGestureRecognizer(new brls::TapGestureRecognizer(refreshButton));
}

void VodDetailActivity::setupActions() {
    this->registerAction("hints/toggle_favorite"_i18n, brls::BUTTON_X, [this](...) {
        this->toggleFavorite();
        return true;
    });
    this->registerAction("tsvitch/download/action"_i18n, brls::BUTTON_RT, [this](...) {
        tsvitch::startChannelDownload(this->focusedItem());
        return true;
    });
    // The box around the synopsis takes the focus only while the plot is cut short; A opens all of it
    aboutBox->expandable = [this]() { return plot->isTruncated(); };
    aboutBox->registerAction("tsvitch/detail/read_more"_i18n, brls::BUTTON_A, [this](...) {
        this->showAbout();
        return true;
    });
    aboutBox->addGestureRecognizer(new brls::TapGestureRecognizer(aboutBox));
    this->registerAction("tsvitch/detail/mark_watched"_i18n, brls::BUTTON_Y, [this](...) {
        this->toggleWatched();
        return true;
    });
}

void VodDetailActivity::toggleWatched() {
    if (!isSeries()) return;
    auto* cell = dynamic_cast<EpisodeCell*>(episodeGrid->getFocusedItem());
    if (!cell) return;
    const std::string url = cell->getUrl();
    tsvitch::WatchedManager::setWatched(url, !tsvitch::WatchedManager::isWatched(url));
    this->updateWatchedIcons();
}

void VodDetailActivity::updateWatchedIcons() {
    if (!isSeries()) return;
    for (auto* row : episodeGrid->getGridItems())
        if (auto* cell = dynamic_cast<EpisodeCell*>(row)) cell->refreshWatched();
}

void VodDetailActivity::showAbout() {
    std::string text = lastDetails.plot;
    if (!lastDetails.director.empty())
        text += "\n\n" + brls::getStr("tsvitch/xtream/details/director") + " " + lastDetails.director;
    if (!lastDetails.cast.empty())
        text += "\n\n" + brls::getStr("tsvitch/xtream/details/cast") + " " + lastDetails.cast;
    if (text.empty()) return;
    auto* dialog = new brls::Dialog(text);
    dialog->addButton("hints/ok"_i18n, []() {});
    dialog->open();
}

void VodDetailActivity::loadMovie() {
    std::weak_ptr<int> token = requestToken;
    tsvitch::fetchMovie(
        item,
        [this, token](const tsvitch::VodDetails& details) {
            if (!token.expired()) this->showDetails(details);
        },
        [](const std::string&) {});  // already logged: the movie can be played all the same
}

void VodDetailActivity::loadSeries() {
    const int id             = ++*requestToken;
    std::weak_ptr<int> token = requestToken;
    auto isCurrent           = [token, id]() {
        auto current = token.lock();
        return current && *current == id;
    };
    // The focus cannot stay on a row that is about to be removed
    if (seasonGrid->getFocusedItem() || episodeGrid->getFocusedItem()) brls::Application::giveFocus(refreshButton);
    seasonGrid->clearData();
    seasonGrid->setVisibility(brls::Visibility::INVISIBLE);
    episodeGrid->showSkeleton();
    tsvitch::fetchSeries(
        item,
        [this, isCurrent](const tsvitch::SeriesDetails& details) {
            if (!isCurrent()) return;
            series = details;
            this->showDetails(series.about);
            this->showSeasons();
        },
        [this, isCurrent](const std::string& message) {
            if (isCurrent()) episodeGrid->setError(message);
        });
}

void VodDetailActivity::showDetails(const tsvitch::VodDetails& details) {
    lastDetails = details;
    facts->setText(joinFacts({details.year, details.genre, details.duration,
                              details.rating.empty() ? "" : "★ " + details.rating}));
    plot->setText(details.plot);
    plot->setVisibility(details.plot.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    director->setText(details.director);
    cast->setText(details.cast);
    const bool showPeople = !isSeries();
    directorRow->setVisibility(showPeople && !details.director.empty() ? brls::Visibility::VISIBLE
                                                                       : brls::Visibility::GONE);
    castRow->setVisibility(showPeople && !details.cast.empty() ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (item.logo.empty() && !details.cover.empty()) ImageHelper::with(cover)->load(details.cover);
    this->requestTmdb();
}

void VodDetailActivity::requestTmdb() {
    auto& tmdb = tsvitch::TmdbService::instance();
    int type = 0, id = Catalog::instance().tmdbOf(item, type);
    if (!tmdb.enabled() || id <= 0) return;
    auto alive = this->alive;
    tmdb.details(type, id, [this, alive, id](const tsvitch::TmdbDetails& result) {
        if (alive->load() && result.ok) this->showTmdb(id, result);
    });
}

void VodDetailActivity::showTmdb(int tmdb, const tsvitch::TmdbDetails& details) {
    tmdbTrailers = details.trailers;
    this->updateTrailerButton();
    // The provider does not always give a rating: TMDB's fills the facts line when it is missing
    if (lastDetails.rating.empty() && details.votes > 0)
        facts->setText(joinFacts({lastDetails.year, lastDetails.genre, lastDetails.duration,
                                  fmt::format("★ {:.1f}", details.vote)}));
    // A series keeps its room for seasons and episodes; the shelf is for movies
    if (isSeries()) return;

    // The other movies of its film series first, then what TMDB recommends; only titles the catalogue has
    std::vector<tsvitch::LiveM3u8> similar;
    std::unordered_set<int64_t> seen{TmdbStore::key(1, tmdb)};
    for (const auto& movie : tsvitch::discover::sameCollection(details.collection))
        if (seen.insert(TmdbStore::key(1, movie.tmdb)).second) similar.push_back(movie);
    for (const auto& ref : details.recommendations) {
        if (similar.size() >= 15) break;
        const auto* found = Catalog::instance().find(ref.type, ref.id);
        if (found && seen.insert(TmdbStore::key(ref.type, ref.id)).second) similar.push_back(*found);
    }
    if (similar.size() < 3) return;

    tsvitch::discover::Shelf shelf;
    shelf.id    = "similar";
    shelf.title = "tsvitch/detail/similar"_i18n;
    shelf.items = std::move(similar);
    auto alive  = this->alive;
    similarBox->clearViews();
    similarBox->addView(new DiscoverShelfView(
        std::move(shelf),
        [alive](const tsvitch::LiveM3u8& other) {
            if (alive->load()) Intent::openDetails(other, nullptr);
        },
        nullptr, true));
    similarBox->setVisibility(brls::Visibility::VISIBLE);
    plot->setMaxRows(3);
}

void VodDetailActivity::updateTrailerButton() {
    trailerButton->setVisibility(tmdbTrailers.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}

void VodDetailActivity::openTrailer() {
    if (tmdbTrailers.empty()) return;
    Intent::openTrailer(item.title, tmdbTrailers);
}

void VodDetailActivity::showSeasons() {
    if (series.seasons.empty()) {
        episodeGrid->setEmpty("tsvitch/xtream/series/empty"_i18n);
        return;
    }
    // The season is kept when the page is refreshed
    if (selectedSeason >= series.seasons.size()) selectedSeason = 0;
    seasonGrid->setVisibility(brls::Visibility::VISIBLE);
    seasonGrid->setDefaultCellFocus(selectedSeason);
    seasonGrid->setDataSource(new SeasonDataSource(series.seasons, [this](size_t index) { this->selectSeason(index); }));
    selectSeason(selectedSeason);
    if (brls::Application::getCurrentFocus() == favoriteButton.getView()) brls::Application::giveFocus(episodeGrid);
}

void VodDetailActivity::selectSeason(size_t index) {
    if (index >= series.seasons.size()) return;
    selectedSeason = index;
    if (auto* source = dynamic_cast<SeasonDataSource*>(seasonGrid->getDataSource())) source->selected = index;
    for (auto* row : seasonGrid->getGridItems())
        if (auto* cell = dynamic_cast<GroupCell*>(row)) cell->setSelected(cell->getIndex() == index);
    episodeGrid->setDefaultCellFocus(0);
    episodeGrid->setDataSource(new EpisodeDataSource(series.seasons[index].second, series.durations,
                                                     [this](size_t episode) { this->playEpisode(episode); }));
}

void VodDetailActivity::play(const tsvitch::LiveM3u8ListResult& list, size_t index) {
    // Adult content is not added to the history. The group of an episode is its season.
    if (!ProgramConfig::instance().isAdultCategory(item.groupTitle)) HistoryManager::get()->add(list[index]);
    if (isSeries()) {
        Intent::openEpisodes(list, index, item);
    } else {
        Intent::openLive(list, index, nullptr);
    }
}

void VodDetailActivity::playEpisode(size_t indexInSeason) {
    // The next episode of the last one of a season is in the following season
    tsvitch::LiveM3u8ListResult all;
    size_t first = 0;
    for (size_t i = 0; i < series.seasons.size(); i++) {
        if (i == selectedSeason) first = all.size();
        const auto& episodes = series.seasons[i].second;
        all.insert(all.end(), episodes.begin(), episodes.end());
    }
    play(all, first + indexInSeason);
}

const tsvitch::LiveM3u8& VodDetailActivity::focusedItem() {
    auto* cell = isSeries() ? dynamic_cast<EpisodeCell*>(episodeGrid->getFocusedItem()) : nullptr;
    return cell ? cell->getChannel() : item;
}

void VodDetailActivity::toggleFavorite() {
    FavoriteManager::get()->toggle(focusedItem());
    updateFavorites();
}

void VodDetailActivity::updateFavorites() {
    const auto* favorites = FavoriteManager::get();
    favoriteLabel->setText(favorites->isFavorite(item.url) ? "tsvitch/xtream/details/remove_favorite"_i18n
                                                           : "tsvitch/xtream/details/add_favorite"_i18n);
    if (!isSeries()) return;
    for (auto* row : episodeGrid->getGridItems())
        if (auto* cell = dynamic_cast<EpisodeCell*>(row))
            cell->setFavoriteIcon(favorites->isFavorite(cell->getChannel().url));
}
