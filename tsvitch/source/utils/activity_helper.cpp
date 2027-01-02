#include <iostream>
#include <borealis/core/application.hpp>
#include <borealis/core/thread.hpp>

#include "activity/live_player_activity.hpp"
#include "activity/settings_activity.hpp"
#include "activity/main_activity.hpp"
#include "activity/hint_activity.hpp"
#include "activity/vod_detail_activity.hpp"
#include "activity/discover_list_activity.hpp"
#include "activity/trailer_activity.hpp"

#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"
#include "utils/stream_helper.hpp"

#ifdef TSVITCH_KODI_ADDONS
#include <memory>
#include "activity/kodi_addon_activity.hpp"
#include "activity/kodi_addons_activity.hpp"
#include "core/kodi_addon_host.hpp"
#endif

namespace {
bool closing = false;
void watchClosing() {
    static bool subscribed = false;
    if (subscribed) return;
    subscribed = true;
    brls::Application::getExitEvent()->subscribe([]() { closing = true; });
}
}  // namespace

bool Intent::isClosing() { return closing; }

void Intent::openDiscoverList(const std::string& collectionId, const std::string& title,
                              std::function<void()> onClose) {
    watchClosing();
    auto activity = new DiscoverListActivity(collectionId, title, std::move(onClose));
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
}

void Intent::openTrailer(const std::string& title, const std::vector<tsvitch::TmdbVideo>& videos) {
    watchClosing();
    auto activity = new TrailerActivity(title, videos);
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
}

void Intent::openLive(const std::vector<tsvitch::LiveM3u8>& channelList, size_t index, std::function<void()> onClose) {
    if (index >= channelList.size()) return;
    if (tsvitch::isXtreamSeriesPlaceholder(channelList[index].url)) {
        openDetails(channelList[index], std::move(onClose));
        return;
    }
    auto activity = new LiveActivity(channelList, index, onClose);
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
}

void Intent::openEpisodes(const std::vector<tsvitch::LiveM3u8>& episodes, size_t index,
                          const tsvitch::LiveM3u8& series) {
    if (index >= episodes.size()) return;
    auto activity = new LiveActivity(episodes, index);
    activity->setSeries(series.title, series.groupTitle);
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
}

void Intent::openDetails(const tsvitch::LiveM3u8& item, std::function<void()> onClose) {
    auto activity = new VodDetailActivity(item, std::move(onClose));
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
}

void Intent::expandLive(const std::vector<tsvitch::LiveM3u8>& channelList, size_t index,
                        std::function<void(const tsvitch::LiveM3u8&, bool)> onReturn) {
    if (index >= channelList.size()) return;
    auto activity = new LiveActivity(channelList, index);
    activity->continuePlayback(std::move(onReturn));
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
}

void Intent::openSettings(std::function<void()> onClose) {
    auto activity = new SettingsActivity(onClose);
    brls::Application::pushActivity(activity);
    registerFullscreen(activity);
}

void Intent::openHint() { brls::Application::pushActivity(new HintActivity()); }

void Intent::openMain() {
    auto activity = new MainActivity();
    brls::Application::pushActivity(activity);
    registerFullscreen(activity);
}

void Intent::openKodiAddonRoot(const std::string& addonDir, const std::string& pythonHostDir,
                               const std::string& profileDir, const std::string& title) {
#ifdef TSVITCH_KODI_ADDONS
    watchClosing();
    // The addon folder name is its id (e.g. "plugin.video.raitv").
    std::string id = addonDir;
    auto slash     = id.find_last_of("/\\");
    if (slash != std::string::npos) id = id.substr(slash + 1);
    std::string route = "plugin://" + id + "/";

    auto host     = std::make_shared<tsvitch::KodiAddonHost>(pythonHostDir, addonDir, profileDir);
    auto activity = new KodiAddonActivity(host, route, title);
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
#else
    (void)addonDir;
    (void)pythonHostDir;
    (void)profileDir;
    (void)title;
#endif
}

void Intent::openKodiAddonsScreen() {
#ifdef TSVITCH_KODI_ADDONS
    watchClosing();
    auto activity = new KodiAddonsActivity();
    brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
    registerFullscreen(activity);
#endif
}

void Intent::_registerFullscreen(brls::Activity* activity) { (void)activity; }
