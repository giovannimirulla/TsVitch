#pragma once

#include <borealis/core/box.hpp>
#include <borealis/views/label.hpp>

#include <vector>

#include "api/tsvitch/result/home_live_result.h"
#include "view/auto_tab_frame.hpp"

class RecyclingGrid;
class CustomButton;

// Tab showing a saved list of channels
class HomeChannels : public AttachedView {
public:
    void onCreate() override { refresh(); }
    void onShow() override { refresh(); }

    void refresh();

protected:
    HomeChannels(const std::string& title, const std::string& emptyMessage);

    virtual const tsvitch::LiveM3u8ListResult& getChannels() = 0;

    // The list the grid actually shows: all of getChannels() unless a subclass narrows it (favorites by kind)
    virtual const tsvitch::LiveM3u8ListResult& visibleChannels() { return getChannels(); }

    // The channel of the focused card, or nullptr
    const tsvitch::LiveM3u8* focusedChannel();
    // Updates the list and gives the focus to the item, or to the one that took its place
    void returnTo(const std::string& url, size_t index);

    BRLS_BIND(RecyclingGrid, recyclingGrid, "home/channels/recyclingGrid");
    BRLS_BIND(CustomButton, clearButton, "home/channels/clear");
    BRLS_BIND(brls::Box, kindsBox, "home/channels/kinds");

private:
    void toggleFavorite();

    std::string emptyMessage;
    BRLS_BIND(brls::Label, title, "home/channels/title");
};

class HomeFavorites : public HomeChannels {
public:
    HomeFavorites();
    void onCreate() override;
    void onShow() override;
    static View* create();

protected:
    const tsvitch::LiveM3u8ListResult& getChannels() override;
    // Only the favorites of the chosen kind, when more than one kind is present
    const tsvitch::LiveM3u8ListResult& visibleChannels() override;

private:
    // Rebuilds the kind chips and the filtered list from the current favorites
    void rebuild();
    void selectKind(int kind);
    void stepKind(int delta);

    int selectedKind = -1;                   // 0=live, 1=movie, 2=series; -1 shows everything
    std::vector<int> kinds;                  // the kinds actually present, in order
    std::vector<CustomButton*> kindViews;    // one chip per kind, same order as kinds
    tsvitch::LiveM3u8ListResult filtered;    // what visibleChannels returns
    bool wired = false;
};

class HomeHistory : public HomeChannels {
public:
    HomeHistory();
    void onCreate() override;
    static View* create();

protected:
    const tsvitch::LiveM3u8ListResult& getChannels() override;

private:
    void removeFocused();
    void confirmClear();
    bool wired = false;
};
