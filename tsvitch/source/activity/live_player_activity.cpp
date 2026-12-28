#include "activity/live_player_activity.hpp"

#include <utility>

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/thread.hpp>
#include <algorithm>
#include <ctime>

#include "analytics.h"
#include "api/playlist_client.hpp"
#include "core/FavoriteManager.hpp"
#include "core/HistoryManager.hpp"
#include "tsvitch.h"
#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"
#include "utils/download_helper.hpp"
#include "utils/playback_position_manager.hpp"
#include "utils/shader_helper.hpp"
#include "utils/stream_helper.hpp"
#include "view/guide_dialog.hpp"
#include "view/mpv_core.hpp"
#include "view/video_view.hpp"

using namespace brls::literals;

// The channel starts without an ad when the backend does not answer in time
static constexpr long AD_WAIT_MS = 3000;

// An ad that arrived when the channel had already started. The backend counts it as shown
// and does not send another one for a while, so it is kept for the next channel.
static std::string lateAd;
// A live stream paused for longer than this is stopped, since it cannot be resumed from where it was
static constexpr long LIVE_PAUSE_MS = 5000;

LiveActivity::LiveActivity(const std::vector<tsvitch::LiveM3u8>& channels, size_t startIndex,
                           std::function<void()> onClose)
    : onCloseCallback(std::move(onClose)), channelList(channels), currentChannelIndex(startIndex) {
    if (currentChannelIndex >= channelList.size()) currentChannelIndex = 0;
    if (!channelList.empty()) liveData = channelList[currentChannelIndex];
    ShaderHelper::instance().clearShader(false);
}

LiveActivity::~LiveActivity() {
    savePosition();
    guideTimer.stop();
    brls::cancelDelay(toggleDelayIter);
    if (mpvSubscribed) MPVCore::instance().getEvent()->unsubscribe(mpvSubscription);
    if (video) {
        video->setOnEndCallback(nullptr);
        video->setOnErrorCallback(nullptr);
        video->setCustomToggleAction(nullptr);
        video->setGuideCallback(nullptr);
    }
    const bool keepPlaying = onReturnCallback && !isAd && tsvitch::isLiveStream(liveData);
    if (video && !keepPlaying) video->stop();
    if (onReturnCallback) onReturnCallback(liveData, keepPlaying);
    if (onCloseCallback) onCloseCallback();
}

void LiveActivity::continuePlayback(OnReturn callback) {
    alreadyPlaying   = true;
    onReturnCallback = std::move(callback);
}

void LiveActivity::setSeries(const std::string& title, const std::string& category) {
    seriesTitle    = title;
    seriesCategory = category;
}

// Back from a window over the video, that kept the controls visible
void LiveActivity::onResume() {
    Activity::onResume();
    if (video && !video->isOSDLock()) video->showOSD(!MPVCore::instance().isPaused());
}

void LiveActivity::onContentAvailable() {
    video = static_cast<VideoView*>(this->getView("video"));
    if (!video) {
        brls::Logger::error("LiveActivity: VideoView not found in layout");
        return;
    }

    MPVCore::instance().setAspect(
        ProgramConfig::instance().getSettingItem(SettingItem::PLAYER_ASPECT, std::string{"-1"}));

    registerActions();

    video->hideSubtitleSetting();
    video->hideVideoRelatedSetting();
    video->hideBottomLineSetting();
    video->hideHighlightLineSetting();
    video->disableCloseOnEndOfFile();
    video->setFullscreenIcon(true);
    video->setFavoriteCallback([this](bool) { FavoriteManager::get()->toggle(this->liveData); });

    video->setGuideCallback([this]() { this->openGuide(); });

    video->setOnErrorCallback([this]() {
        if (!isAd) return false;
        // Outside of the event that is being handled
        std::weak_ptr<int> token = requestToken;
        brls::sync([this, token]() {
            if (!token.expired() && isAd) this->startLive();
        });
        return true;
    });
    video->setCustomToggleAction([this]() {
        auto& mpv = MPVCore::instance();
        if (mpv.isStopped()) {
            this->startLive();
            return;
        }
        if (mpv.isPaused()) {
            mpv.resume();
            return;
        }
        video->showOSD(false);
        mpv.pause();
        brls::cancelDelay(toggleDelayIter);
        if (!video->isLive()) return;
        toggleDelayIter = brls::delay(LIVE_PAUSE_MS, []() {
            if (MPVCore::instance().isPaused()) MPVCore::instance().stop();
        });
    });
    mpvSubscription = MPVCore::instance().getEvent()->subscribe([this](MpvEventEnum event) { this->onMpvEvent(event); });
    mpvSubscribed   = true;

    guideTimer.setCallback([this]() {
        const bool ended = guide.now.stop && std::time(nullptr) >= guide.now.stop;
        if (ended) {
            this->loadGuide();
        } else {
            this->showGuide();  // moves the progress of the programme on
        }
    });
    guideTimer.start(30000);

#ifdef __ANDROID__
    // On Android the view must be attached to the tree before its labels change
    std::weak_ptr<int> token = requestToken;
    brls::sync([this, token]() {
        if (!token.expired()) this->showChannel();
    });
#else
    showChannel();
#endif
    GA("open_live");
}

void LiveActivity::registerActions() {
    video->registerAction("", brls::BUTTON_B, [this](...) {
        this->goBack();
        return true;
    });
#ifdef __ANDROID__
    video->registerAction("", brls::BUTTON_START, [](...) {
        Intent::openSettings(nullptr);
        return true;
    });
#else
    video->registerAction("hints/toggle_favorite"_i18n, brls::BUTTON_X, [this](...) {
        if (!isAd) video->toggleFavorite();
        return true;
    });
    // Y shows the controls, RT changes the volume together with up and down
    video->registerAction("tsvitch/download/action"_i18n, brls::BUTTON_LT, [this](...) {
        if (!isAd) tsvitch::startChannelDownload(liveData);
        return true;
    });
    video->registerAction("hints/next_channel"_i18n, brls::BUTTON_RB, [this](...) {
        this->switchChannel(1);
        return true;
    });
    video->registerAction("hints/previous_channel"_i18n, brls::BUTTON_LB, [this](...) {
        this->switchChannel(-1);
        return true;
    });
#endif
}

void LiveActivity::goBack() {
    if (!video->isOSDLock() && video->leaveControls()) return;
    if (video->isOSDLock() || (video->getTvControlMode() && video->isOSDShown())) {
        video->toggleOSD();
    } else {
        brls::Application::popActivity();
    }
}

static std::string joinDetails(const std::string& first, const std::string& second) {
    return first.empty() || second.empty() ? first + second : first + "  •  " + second;
}

void LiveActivity::showDetails() {
    const bool isEpisode = !seriesTitle.empty();
    // The title of an episode often begins with the one of the series
    const bool addSeries = isEpisode && liveData.title.rfind(seriesTitle, 0) != 0;
    video->setTitle(addSeries ? seriesTitle + " - " + liveData.title : liveData.title);

    std::string position;
    if (channelList.size() > 1 && (isEpisode || tsvitch::isLiveStream(liveData)))
        position = brls::getStr("tsvitch/player/position", currentChannelIndex + 1, channelList.size());
    video->setDetails(liveData.logo, joinDetails(isEpisode ? seriesCategory : liveData.groupTitle, position));
}

void LiveActivity::switchChannel(int step) {
    if (isAd) return;
    if (video->isOSDLock()) {
        video->toggleOSD();
        return;
    }
    const size_t target = currentChannelIndex + step;  // wraps around below zero
    if (target >= channelList.size()) {
        brls::Application::popActivity();
        return;
    }
    savePosition();
    video->stop();
    // What was kept out of the history when it was opened, such as an adult series, stays out
    const auto& recent = HistoryManager::get()->recent();
    const bool record  = std::any_of(recent.begin(), recent.end(),
                                     [this](const tsvitch::LiveM3u8& item) { return item.url == liveData.url; });
    currentChannelIndex = target;
    liveData            = channelList[target];
    if (record && !ProgramConfig::instance().isAdultCategory(liveData.groupTitle)) HistoryManager::get()->add(liveData);
    showChannel();
}

void LiveActivity::showChannel() {
    ++*requestToken;
    guide = {};
    showGuide();
    showDetails();
    video->setFavoriteIcon(FavoriteManager::get()->isFavorite(liveData.url));
    video->setStatusLabelLeft("");
    if (alreadyPlaying) {
        startLive();
    } else {
        play();
    }
    loadGuide();
}

void LiveActivity::play() {
    // Downloaded videos must also work without a connection
    if (!CLIENT::isConfigured() || liveData.url.find("://") == std::string::npos) {
        startLive();
        return;
    }
    if (!lateAd.empty()) {
        startAd(std::exchange(lateAd, ""));
        return;
    }
    auto pending             = std::make_shared<bool>(true);
    std::weak_ptr<int> token = requestToken;
    const int id             = *requestToken;
    // Returns false when the player is not waiting any more
    auto proceed = [this, pending, token, id](const std::string& url) {
        auto current = token.lock();
        if (!current || *current != id || !*pending) return false;
        *pending = false;
        if (url.empty()) {
            this->startLive();
        } else {
            this->startAd(url);
        }
        return true;
    };
    CLIENT::get_ad([proceed](const std::string& url) {
        if (!proceed(url) && !url.empty()) lateAd = url;
    });
    if (*pending) brls::delay(AD_WAIT_MS, [proceed]() { proceed(""); });
}

void LiveActivity::startAd(const std::string& url) {
    isAd = true;
    video->setAdMode();
    video->showVideoProgressSlider();
    video->disableProgressSliderSeek(true);
    video->setOnEndCallback([this]() {
        std::weak_ptr<int> token = requestToken;
        brls::sync([this, token]() {
            if (!token.expired() && isAd) this->startLive();
        });
    });
    video->setUrl(url);
}

void LiveActivity::startLive() {
    isAd = false;
    if (liveData.url.empty()) return;
    video->setOnEndCallback(nullptr);
    video->disableProgressSliderSeek(false);

    const bool live = tsvitch::isLiveStream(liveData);
    restorePosition = !live;
    updateMode(live);
    if (std::exchange(alreadyPlaying, false)) {
        if (MPVCore::instance().isPlaying()) video->hideLoading();
        video->refreshToggleIcon();
        video->showOSD();
        return;
    }
    video->setUrl(liveData.url);
}

void LiveActivity::onMpvEvent(MpvEventEnum event) {
    if (isAd) return;
    // Some playlists do not tell movies from channels, but only the former can be sought freely.
    // The duration is not enough: for a broadcast mpv reports the length of its cache.
    if (event == MpvEventEnum::UPDATE_DURATION || event == MpvEventEnum::SEEKABLE_CHANGE) {
        auto& mpv           = MPVCore::instance();
        const bool seekable = mpv.duration > 0 && mpv.seekable && !mpv.partially_seekable;
        const bool live     = tsvitch::isLiveStream(liveData) && !seekable;
        if (live != video->isLive()) updateMode(live);
    }
    if (event != MpvEventEnum::MPV_LOADED) return;
    if (!restorePosition) return;
    restorePosition        = false;
    const int64_t position = tsvitch::PlaybackPositionManager::getPosition(liveData.url);
    if (position > 0) MPVCore::instance().seek(position);
}

void LiveActivity::updateMode(bool live) {
    if (live) {
        video->setLiveMode();
        video->hideVideoProgressSlider();
    } else {
        video->setVideoMode();
        video->showVideoProgressSlider();
    }
}

void LiveActivity::savePosition() {
    if (isAd || tsvitch::isLiveStream(liveData)) return;
    auto& mpv = MPVCore::instance();
    tsvitch::PlaybackPositionManager::savePosition(liveData.url, mpv.playback_time, mpv.duration);
}

void LiveActivity::loadGuide() {
    std::weak_ptr<int> token = requestToken;
    const int id             = *requestToken;
    tsvitch::fetchNowNext(liveData, [this, token, id](const tsvitch::NowNext& result) {
        auto current = token.lock();
        if (!current || *current != id) return;
        guide = result;
        this->showGuide();
    });
}

void LiveActivity::showGuide() { video->setNowNext(guide); }

void LiveActivity::openGuide() {
    if (guideDialog) return;
    std::weak_ptr<int> token = requestToken;
    const int id             = *requestToken;
    guideDialog              = new GuideDialog(liveData.title);
    guideDialog->setOnClose([this, token]() {
        if (!token.expired()) guideDialog = nullptr;
    });
    video->showOSD(false);
    brls::Application::pushActivity(new brls::Activity(guideDialog), brls::TransitionAnimation::NONE);
    tsvitch::fetchProgrammes(liveData, [this, token, id](const std::vector<tsvitch::Programme>& programmes) {
        auto current = token.lock();
        if (!current || *current != id) return;
        guide = tsvitch::findNowNext(programmes, std::time(nullptr));
        this->showGuide();
        if (guideDialog) guideDialog->setProgrammes(programmes);
    });
}
