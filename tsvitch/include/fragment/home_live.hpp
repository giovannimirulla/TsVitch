#pragma once

#include <borealis/views/label.hpp>
#include <map>
#include <memory>
#include <set>

#include "core/channel_groups.hpp"
#include "core/playlist_parser.hpp"
#include "utils/activity_helper.hpp"
#include "view/auto_tab_frame.hpp"
#include "view/recycling_grid.hpp"

class CustomButton;
class LivePreview;

// Row of a list of categories or seasons
class GroupCell : public RecyclingGridItem {
public:
    GroupCell();

    void setData(const std::string& name, const std::string& channelCount, bool selected);
    void setSelected(bool selected);

    void prepareForReuse() override;

private:
    BRLS_BIND(brls::Label, title, "title");
    BRLS_BIND(brls::Label, count, "count");
};

// Main tab. With a M3U playlist it shows its channels; with an Xtream account it starts from three
// cards (Live TV / Movies / Series).
class HomeLive : public AttachedView {
public:
    HomeLive();
    ~HomeLive() override;

    void onShow() override;
    void onHide() override;

    static View* create();

private:
    enum class Page { HUB, CHANNELS };

    void onSourceChanged();
    void setChannelActions(bool available);
    void showHub();
    void showChannels(int contentType);
    void load(bool forceRefresh);
    void showError(const std::string& message);

    // Starts a request: results of the previous ones are ignored from now on
    int beginRequest();
    static bool isCurrent(const std::weak_ptr<int>& request, int id);

    const tsvitch::LiveM3u8ListResult& items() const;
    // Builds the category list and selects one of them
    void showItems();
    void selectGroup(size_t index, bool open = true);
    void showGroup(const tsvitch::ChannelGroup& group);
    std::vector<tsvitch::ChannelGroup> buildGroups(const std::vector<std::string>& categories) const;
    // The favorites and the locked categories may have changed
    void updateGroupCounts();
    void showCards(tsvitch::LiveM3u8ListResult channels);
    // Live channels have a layout of their own: one list on the left, first of the categories and then of
    // the channels of the chosen one, and the small player on the right
    void setLiveLayout(bool enabled);
    bool isLiveLayout() const;
    void setListOpen(bool open);
    // Where the items are shown in the current layout
    RecyclingGrid* grid();
    // The first press plays the channel in the preview, the second one expands it
    void previewChannel(const tsvitch::LiveM3u8ListResult& list, size_t index);
    void expandPreview();
    // Plays the last channel of the history, unless there is one already or the page is not on screen
    void resumeLastChannel();
    bool isOnScreen();
    bool isLocked(const std::string& category) const;
    bool isLocked(const tsvitch::ChannelGroup& group) const;
    void askPin(const tsvitch::ChannelGroup& group);

    void search();
    void filter(const std::string& key);
    void cancelSearch();
    void refresh();
    void goBack();
    void confirmExit();
    void toggleFavorite();
    // Shows again which items are favorites, after they changed outside of this page
    void updateFavorites();
    void updateLabels();

    Page page       = Page::CHANNELS;
    int contentType = 0;
    bool searching  = false;
    bool loading    = false;
    bool ready      = false;  // actions registered and first load started
    bool tabShown   = false;

    std::map<int, tsvitch::LiveM3u8ListResult> channels;  // by content type
    std::map<int, size_t> selectedGroup;
    long long loadedAt = 0;
    tsvitch::LiveM3u8ListResult previewList;  // the channels that the fullscreen player can move to
    size_t previewIndex = 0;
    bool listOpen       = false;              // the channels are shown instead of the categories
    std::set<std::string> unlockedGroups;  // until the app is closed

    std::shared_ptr<int> requestId = std::make_shared<int>(0);

    brls::Event<>::Subscription m3u8Subscription;
    brls::Event<>::Subscription modeSubscription;
    brls::Event<XtreamData>::Subscription xtreamSubscription;

    BRLS_BIND(RecyclingGrid, recyclingGrid, "home/live/recyclingGrid");
    BRLS_BIND(RecyclingGrid, channelList, "home/live/channelList");
    BRLS_BIND(LivePreview, preview, "home/live/preview");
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
