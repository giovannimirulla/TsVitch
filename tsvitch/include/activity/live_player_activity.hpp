#pragma once

#include <borealis/core/activity.hpp>
#include <borealis/core/timer.hpp>
#include <functional>
#include <memory>
#include <vector>

#include "core/epg_parser.hpp"
#include "tsvitch/result/home_live_result.h"
#include "utils/event_helper.hpp"

class GuideDialog;
class VideoView;

// Fullscreen player for live channels, movies, episodes and downloaded files
class LiveActivity : public brls::Activity {
public:
    CONTENT_FROM_XML_RES("activity/video_activity.xml");

    explicit LiveActivity(const std::vector<tsvitch::LiveM3u8>& channels, size_t startIndex,
                          std::function<void()> onClose = nullptr);

    // Receives the last channel, and whether it is still playing
    using OnReturn = std::function<void(const tsvitch::LiveM3u8& channel, bool playing)>;

    // To be called before showing the activity: the first channel is already playing, and a live channel
    // is not stopped when the activity is closed
    void continuePlayback(OnReturn callback);

    // To be called before showing the activity: the list holds the episodes of this series
    void setSeries(const std::string& title, const std::string& category);

    void onContentAvailable() override;
    void onResume() override;

    ~LiveActivity() override;

private:
    void registerActions();
    void goBack();
    // Moves to the previous (-1) or next (+1) channel; closes the player past the ends of the list
    void switchChannel(int step);
    void showChannel();
    void showDetails();

    // Plays an ad first, when the backend has one
    void play();
    void startAd(const std::string& url);
    void startLive();
    void onMpvEvent(MpvEventEnum event);
    void updateMode(bool live);
    void savePosition();

    void loadGuide();
    void showGuide();
    void openGuide();

    VideoView* video = nullptr;
    std::function<void()> onCloseCallback;
    OnReturn onReturnCallback;
    bool alreadyPlaying = false;

    std::vector<tsvitch::LiveM3u8> channelList;
    size_t currentChannelIndex = 0;
    tsvitch::LiveM3u8 liveData;
    std::string seriesTitle;
    std::string seriesCategory;

    bool isAd                = false;
    bool restorePosition     = false;
    size_t toggleDelayIter   = 0;
    // Changes at every channel and expires with the activity: late answers of an older request are ignored
    std::shared_ptr<int> requestToken = std::make_shared<int>(0);

    tsvitch::NowNext guide;
    GuideDialog* guideDialog = nullptr;  // only while it is open
    brls::RepeatingTimer guideTimer;

    MPVEvent::Subscription mpvSubscription;
    bool mpvSubscribed = false;
};
