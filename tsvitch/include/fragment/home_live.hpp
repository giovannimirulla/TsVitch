#pragma once

#include <borealis/views/label.hpp>
#include <map>
#include <memory>
#include <set>

#include "core/playlist_parser.hpp"
#include "utils/activity_helper.hpp"
#include "view/auto_tab_frame.hpp"

class RecyclingGrid;
class CustomButton;

// Main tab. With a M3U playlist it shows its channels; with an Xtream account it starts from three
// cards (Live TV / Movies / Series), and a series opens the list of its episodes.
class HomeLive : public AttachedView {
public:
    HomeLive();
    ~HomeLive() override;

    void onShow() override;

    static View* create();

private:
    enum class Page { HUB, CHANNELS, EPISODES };

    void onSourceChanged();
    void setChannelActions(bool available);
    void showHub();
    void showChannels(int contentType);
    void load(bool forceRefresh);
    void openSeries(const tsvitch::LiveM3u8& series, bool forceRefresh);
    void showError(const std::string& message);

    // Starts a request: results of the previous ones are ignored from now on
    int beginRequest();
    static bool isCurrent(const std::weak_ptr<int>& request, int id);

    const tsvitch::LiveM3u8ListResult& items() const;
    // Builds the category list and selects one of them
    void showItems();
    void selectGroup(size_t index);
    void showGroup(const std::string& group);
    void showCards(tsvitch::LiveM3u8ListResult channels);
    bool isLocked(const std::string& group) const;
    void askPin(const std::string& group);

    void search();
    void filter(const std::string& key);
    void cancelSearch();
    void refresh();
    void goBack();
    void confirmExit();
    void toggleFavorite();
    void updateLabels();

    Page page       = Page::CHANNELS;
    int contentType = 0;
    bool searching  = false;
    bool loading    = false;
    bool ready      = false;  // actions registered and first load started

    std::map<int, tsvitch::LiveM3u8ListResult> channels;  // by content type
    std::map<int, size_t> selectedGroup;
    long long loadedAt = 0;
    tsvitch::LiveM3u8 series;  // the one shown in the episodes page
    tsvitch::LiveM3u8ListResult episodes;
    std::set<std::string> unlockedGroups;  // until the app is closed

    std::shared_ptr<int> requestId = std::make_shared<int>(0);

    brls::Event<>::Subscription m3u8Subscription;
    brls::Event<>::Subscription modeSubscription;
    brls::Event<XtreamData>::Subscription xtreamSubscription;

    BRLS_BIND(RecyclingGrid, recyclingGrid, "home/live/recyclingGrid");
    BRLS_BIND(RecyclingGrid, groupGrid, "dynamic/up/recyclingGrid");
    BRLS_BIND(CustomButton, searchField, "home/search");
    BRLS_BIND(brls::Label, searchLabel, "home/search/label");
    BRLS_BIND(CustomButton, refreshButton, "home/refresh");
    BRLS_BIND(brls::Label, refreshLabel, "home/refresh/label");
    BRLS_BIND(brls::Box, leftColumn, "xtream/left/column");
    BRLS_BIND(brls::Box, contentHub, "xtream/hub");
    BRLS_BIND(CustomButton, hubLive, "xtream/hub/live");
    BRLS_BIND(CustomButton, hubMovies, "xtream/hub/movies");
    BRLS_BIND(CustomButton, hubSeries, "xtream/hub/series");
    BRLS_BIND(CustomButton, backButton, "xtream/content/back");
    BRLS_BIND(brls::Label, backLabel, "xtream/content/back/label");
};
