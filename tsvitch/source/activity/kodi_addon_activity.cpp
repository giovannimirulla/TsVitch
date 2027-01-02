#ifdef TSVITCH_KODI_ADDONS

#include "activity/kodi_addon_activity.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/views/label.hpp>

#include "api/tsvitch/result/home_live_result.h"
#include "core/kodi_addon_host.hpp"
#include "utils/activity_helper.hpp"
#include "view/recycling_grid.hpp"
#include "view/video_card.hpp"

using namespace brls::literals;

namespace {

// Turn a Kodi directory item into the LiveM3u8 the poster card already knows.
tsvitch::LiveM3u8 toLive(const tsvitch::KodiListItem& it) {
    tsvitch::LiveM3u8 live;
    live.title = it.label;
    live.url   = it.url;  // a plugin:// route (folder) or the item's own url
    auto thumb = it.art.find("thumb");
    auto icon  = it.art.find("icon");
    if (thumb != it.art.end())
        live.logo = thumb->second;
    else if (icon != it.art.end())
        live.logo = icon->second;
    live.type = 1;  // treated as VOD for the poster layout
    return live;
}

class KodiBrowseSource : public RecyclingGridDataSource {
public:
    KodiBrowseSource(std::shared_ptr<tsvitch::KodiAddonHost> host, std::vector<tsvitch::KodiListItem> items)
        : host(std::move(host)), items(std::move(items)) {}

    RecyclingGridItem* cellForRow(RecyclingGrid* recycler, size_t index) override {
        auto* card = (RecyclingGridItemLiveVideoCard*)recycler->dequeueReusableCell("Poster");
        card->setChannel(toLive(items[index]), false);
        return card;
    }

    size_t getItemCount() override { return items.size(); }

    void onItemSelected(RecyclingGrid* /*recycler*/, size_t index) override {
        if (index >= items.size()) return;
        const tsvitch::KodiListItem& it = items[index];
        if (it.isFolder) {
            // Descend into the folder, sharing the same interpreter.
            brls::Application::pushActivity(new KodiAddonActivity(host, it.url, it.label),
                                            brls::TransitionAnimation::NONE);
            return;
        }
        // Playable: ask the addon to resolve this route to a real stream URL.
        tsvitch::KodiRunResult resolved = host->runRoute(it.url);
        std::string url = resolved.hasResolved ? resolved.resolvedUrl : it.url;
        if (url.empty()) return;
        tsvitch::LiveM3u8 live = toLive(it);
        live.url               = url;
        Intent::openLive({live}, 0, nullptr);
    }

    void clearData() override { items.clear(); }

private:
    std::shared_ptr<tsvitch::KodiAddonHost> host;
    std::vector<tsvitch::KodiListItem> items;
};

}  // namespace

KodiAddonActivity::KodiAddonActivity(std::shared_ptr<tsvitch::KodiAddonHost> host, std::string route,
                                     std::string title)
    : host(std::move(host)), route(std::move(route)), title(std::move(title)) {}

KodiAddonActivity::~KodiAddonActivity() = default;

void KodiAddonActivity::onContentAvailable() {
    grid->registerCell("Poster", []() { return RecyclingGridItemLiveVideoCard::createPoster(); });
    root->setDefaultFocusedIndex(0);
    titleLabel->setText(title);
    this->load();
}

void KodiAddonActivity::load() {
    if (!host || !host->ready()) {
        grid->setEmpty("tsvitch/kodi/unavailable"_i18n);
        return;
    }
    // NOTE: runs on the UI thread for now; a later pass should move the addon
    // call to a background task so network fetches do not block the UI.
    tsvitch::KodiRunResult result = host->runRoute(route);
    if (!result.ok) {
        grid->setEmpty("tsvitch/kodi/error"_i18n);
        brls::Logger::error("Kodi addon route '{}' failed: {}", route, result.error);
        return;
    }
    if (result.items.empty()) {
        grid->setEmpty("tsvitch/kodi/empty"_i18n);
        return;
    }
    grid->setDataSource(new KodiBrowseSource(host, std::move(result.items)));
}

#endif  // TSVITCH_KODI_ADDONS
