#pragma once

#include <borealis/core/activity.hpp>
#include <borealis/core/bind.hpp>
#include <borealis/views/image.hpp>
#include <borealis/views/label.hpp>
#include <functional>
#include <memory>

#include "core/playlist_parser.hpp"
#include "api/tmdb.hpp"

#include <atomic>

class CustomButton;
class RecyclingGrid;
class SVGImage;
class TextBox;
class ExpandableBox;

// Page of a movie or a series of the Xtream account: what it is about, and the buttons to play it.
// A series also has the list of its seasons and episodes.
class VodDetailActivity : public brls::Activity {
public:
    CONTENT_FROM_XML_RES("activity/vod_detail_activity.xml");

    explicit VodDetailActivity(tsvitch::LiveM3u8 item, std::function<void()> onClose = nullptr);
    ~VodDetailActivity() override;

    void onContentAvailable() override;
    void onResume() override;

private:
    void setupLayout();
    void setupButtons();
    void setupActions();

    void loadMovie();
    void loadSeries();
    void showDetails(const tsvitch::VodDetails& details);
    // TMDB enrichment: the trailer button (movies and series) and, for a movie, a shelf of related titles
    void requestTmdb();
    void showTmdb(int tmdb, const tsvitch::TmdbDetails& details);
    void updateTrailerButton();
    void openTrailer();
    // Opens the full title, synopsis, director and cast when the plot is shown cut short
    void showAbout();
    // Shows or hides the movie's "Start over" button by whether a saved position exists
    void updateRestartButton();
    // Plays the focused item from the very beginning, dropping any saved position
    void restart();
    // Downloads the focused item (a movie, or a series' episodes)
    void downloadFocused();
    // Series: marks the focused episode watched or unwatched, and keeps the ticks in step
    void toggleWatched();
    void updateWatchedIcons();
    void showSeasons();
    void selectSeason(size_t index);

    // The list may hold what follows the chosen item, that the player can move to
    void play(const tsvitch::LiveM3u8ListResult& list, size_t index);
    void playEpisode(size_t indexInSeason);

    // The episode with the focus, or else the movie or the series
    const tsvitch::LiveM3u8& focusedItem();
    void toggleFavorite();
    void updateFavorites();

    bool isSeries() const;

    tsvitch::LiveM3u8 item;
    std::function<void()> onCloseCallback;
    tsvitch::SeriesDetails series;
    size_t selectedSeason = 0;

    // Changes at every request and expires with the activity: late answers are ignored
    std::shared_ptr<int> requestToken = std::make_shared<int>(0);
    // False once the activity is gone: a late TMDB answer must not touch it
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    // The title's YouTube trailers from TMDB (the app's language first); empty hides the button
    std::vector<tsvitch::TmdbVideo> tmdbTrailers;
    // Kept so a late TMDB rating can fill the facts line when the provider gave none
    tsvitch::VodDetails lastDetails;

    BRLS_BIND(brls::Image, cover, "vod/cover");
    BRLS_BIND(brls::Label, title, "vod/title");
    BRLS_BIND(brls::Label, facts, "vod/facts");
    BRLS_BIND(TextBox, plot, "vod/plot");
    BRLS_BIND(ExpandableBox, aboutBox, "vod/about");
    BRLS_BIND(brls::Box, directorRow, "vod/director/row");
    BRLS_BIND(brls::Label, director, "vod/director");
    BRLS_BIND(brls::Box, castRow, "vod/cast/row");
    BRLS_BIND(brls::Label, cast, "vod/cast");
    BRLS_BIND(CustomButton, playButton, "vod/play");
    BRLS_BIND(CustomButton, trailerButton, "vod/trailer");
    BRLS_BIND(CustomButton, restartButton, "vod/restart");
    BRLS_BIND(CustomButton, downloadButton, "vod/download");
    BRLS_BIND(CustomButton, favoriteButton, "vod/favorite");
    BRLS_BIND(brls::Label, favoriteLabel, "vod/favorite/label");
    BRLS_BIND(CustomButton, refreshButton, "vod/refresh");
    BRLS_BIND(brls::Box, episodesBox, "vod/episodes/box");
    BRLS_BIND(brls::Box, similarBox, "vod/similar");
    BRLS_BIND(RecyclingGrid, seasonGrid, "vod/seasons");
    BRLS_BIND(RecyclingGrid, episodeGrid, "vod/episodes");
};
