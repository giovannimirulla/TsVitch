#pragma once

#include <borealis/views/label.hpp>

#include "api/tsvitch/result/home_live_result.h"
#include "view/auto_tab_frame.hpp"

class RecyclingGrid;

// Tab showing a saved list of channels
class HomeChannels : public AttachedView {
public:
    void onCreate() override { refresh(); }
    void onShow() override { refresh(); }

    void refresh();

protected:
    HomeChannels(const std::string& title, const std::string& emptyMessage);

    virtual const tsvitch::LiveM3u8ListResult& getChannels() = 0;

private:
    void toggleFavorite();
    // Updates the list and gives the focus to the item, or to the one that took its place
    void returnTo(const std::string& url, size_t index);

    std::string emptyMessage;
    BRLS_BIND(RecyclingGrid, recyclingGrid, "home/channels/recyclingGrid");
    BRLS_BIND(brls::Label, title, "home/channels/title");
};

class HomeFavorites : public HomeChannels {
public:
    HomeFavorites();
    static View* create();

protected:
    const tsvitch::LiveM3u8ListResult& getChannels() override;
};

class HomeHistory : public HomeChannels {
public:
    HomeHistory();
    static View* create();

protected:
    const tsvitch::LiveM3u8ListResult& getChannels() override;
};
