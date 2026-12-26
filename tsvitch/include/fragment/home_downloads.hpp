#pragma once

#include <borealis/core/timer.hpp>
#include <vector>

#include "core/DownloadManager.hpp"
#include "view/auto_tab_frame.hpp"

class RecyclingGrid;

class HomeDownloads : public AttachedView {
public:
    HomeDownloads();
    ~HomeDownloads() override;

    void onCreate() override;
    void onShow() override;

    static brls::View* create();

private:
    void refresh();
    void showMenu(const DownloadItem& item);
    void play(const DownloadItem& item);

    BRLS_BIND(RecyclingGrid, recyclingGrid, "home/downloads/recyclingGrid");
    std::vector<std::string> shownIds;
    brls::RepeatingTimer refreshTimer;
};
