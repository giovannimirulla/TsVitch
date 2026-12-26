

#include <iostream>
#include <borealis/core/application.hpp>
#include <borealis/views/dialog.hpp>
#include <borealis/core/thread.hpp>
#include <pystring.h>

#include "activity/live_player_activity.hpp"
#include "activity/settings_activity.hpp"
#include "activity/main_activity.hpp"
#include "activity/hint_activity.hpp"

#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"
#include "utils/xtream_helper.hpp"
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
    auto& config = ProgramConfig::instance();
    auto& api    = tsvitch::XtreamAPI::instance();
    api.setCredentials(config.getXtreamServerUrl(), config.getXtreamUsername(), config.getXtreamPassword());
    if (!api.isConfigured()) {
        showSeriesError("tsvitch/xtream/series/not_configured"_i18n);
        return;
    }

    brls::Application::notify("tsvitch/xtream/series/loading"_i18n);
    api.getSeriesInfo(series.id, [series, onClose](const tsvitch::XtreamSeriesInfo& info, bool ok, const std::string&) {
        if (!ok) {
            showSeriesError("tsvitch/xtream/series/load_error"_i18n);
            return;
        }
        auto seasons = tsvitch::XtreamAPI::instance().buildEpisodes(info, series);
        if (seasons.empty()) {
            showSeriesError("tsvitch/xtream/series/empty"_i18n);
            return;
        }
        std::vector<std::string> names;
        for (const auto& season : seasons) names.push_back(season.first);

        BaseDropdown::text(series.title, names, [seasons, onClose](int index) {
            if (index < 0 || index >= (int)seasons.size()) return;
            const auto episodes = seasons[index].second;
            std::vector<std::string> titles;
            for (const auto& episode : episodes) titles.push_back(episode.title);
            BaseDropdown::text(seasons[index].first, titles, [episodes, onClose](int episode) {
                if (episode < 0 || episode >= (int)episodes.size()) return;
                Intent::openLive(episodes, episode, onClose);
            });
        });
    });
}

void Intent::openLive(const std::vector<tsvitch::LiveM3u8>& channelList, size_t index, std::function<void()> onClose) {
    if (index < channelList.size() && pystring::startswith(channelList[index].url, "xtream-series://")) {
        showSeriesEpisodes(channelList[index], onClose);
    } else {
        auto activity = new LiveActivity(channelList, index, onClose);
        brls::Application::pushActivity(activity, brls::TransitionAnimation::NONE);
        registerFullscreen(activity);
    }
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
