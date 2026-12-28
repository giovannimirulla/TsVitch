#include <iostream>
#include <borealis/core/application.hpp>
#include <borealis/views/dialog.hpp>
#include <borealis/core/thread.hpp>

#include "activity/live_player_activity.hpp"
#include "activity/settings_activity.hpp"
#include "activity/main_activity.hpp"
#include "activity/hint_activity.hpp"

#include "api/playlist_client.hpp"
#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"
#include "utils/stream_helper.hpp"
#include "view/grid_dropdown.hpp"

using namespace brls::literals;

static void showSeriesError(const std::string& message) {
    auto dialog = new brls::Dialog(message);
    dialog->addButton("hints/ok"_i18n, []() {});
    dialog->open();
}

// Opens the season and episode pickers for a series saved in favorites or history.
static void showSeriesEpisodes(const tsvitch::LiveM3u8& series, std::function<void()> onClose) {
    brls::Application::notify("tsvitch/xtream/series/loading"_i18n);
    auto pickEpisode = [onClose](const std::string& title, const tsvitch::LiveM3u8ListResult& episodes) {
        std::vector<std::string> titles;
        for (const auto& episode : episodes) titles.push_back(episode.title);
        BaseDropdown::text(title, titles, [episodes, onClose](int index) {
            if (index >= 0 && index < (int)episodes.size()) Intent::openLive(episodes, index, onClose);
        });
    };
    tsvitch::fetchEpisodes(
        series,
        [series, pickEpisode](const tsvitch::SeasonList& seasons) {
            if (seasons.empty()) {
                showSeriesError("tsvitch/xtream/series/empty"_i18n);
                return;
            }
            std::vector<std::string> names;
            for (const auto& season : seasons) names.push_back(season.first);
            BaseDropdown::text(series.title, names, [seasons, pickEpisode](int index) {
                if (index >= 0 && index < (int)seasons.size()) pickEpisode(seasons[index].first, seasons[index].second);
            });
        },
        showSeriesError);
}

void Intent::openLive(const std::vector<tsvitch::LiveM3u8>& channelList, size_t index, std::function<void()> onClose) {
    if (index >= channelList.size()) return;
    if (tsvitch::isXtreamSeriesPlaceholder(channelList[index].url)) {
        showSeriesEpisodes(channelList[index], onClose);
        return;
    }
    auto activity = new LiveActivity(channelList, index, onClose);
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

void Intent::_registerFullscreen(brls::Activity* activity) { (void)activity; }
