#include "view/video_card.hpp"

#include <pystring.h>
#include <fmt/format.h>

#include "view/svg_image.hpp"
#include "view/progress_line.hpp"
#include "utils/number_helper.hpp"
#include "utils/image_helper.hpp"
#include "utils/watched_manager.hpp"
#include "utils/playback_position_manager.hpp"
#include "core/FavoriteManager.hpp"

using namespace brls::literals;

void BaseVideoCard::prepareForReuse() { this->picture->setImageFromRes("pictures/video-card-bg.png"); }

void BaseVideoCard::cacheForReuse() { ImageHelper::clear(this->picture); }

RecyclingGridItemLiveVideoCard::RecyclingGridItemLiveVideoCard(const std::string& layout)
    : posterLayout(layout.find("poster") != std::string::npos) {
    this->inflateFromXMLRes(layout);
}

RecyclingGridItemLiveVideoCard::~RecyclingGridItemLiveVideoCard() { ImageHelper::clear(this->picture); }

void RecyclingGridItemLiveVideoCard::setChannel(const tsvitch::LiveM3u8& channel, bool showGroup, bool loadPicture) {
    this->liveData      = channel;
    this->pictureLoaded = false;
    this->labelTitle->setText(channel.title);

    if (posterLayout) {
        // Movies and series: the category was already chosen, so the card shows the year and the rating
        this->labelChno->setText(channel.year > 0 ? std::to_string(channel.year) : "");
        if (channel.rating > 0) {
            this->labelGroup->setText(fmt::format("\u2605 {:.1f}", channel.rating));
            this->boxHint->setVisibility(brls::Visibility::VISIBLE);
        } else {
            this->boxHint->setVisibility(brls::Visibility::GONE);
        }
        if (loadPicture) this->loadPicture();
        this->showWatchState();
    } else {
        this->labelGroup->setText(channel.groupTitle);
        if (this->labelGroup->getVisibility() != brls::Visibility::GONE)
            this->boxHint->setVisibility(!showGroup || channel.groupTitle.empty() ? brls::Visibility::GONE
                                                                                  : brls::Visibility::VISIBLE);
        this->labelChno->setText(channel.chno);
        this->boxChno->setVisibility(channel.chno.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
        if (channel.logo.rfind("http", 0) == 0) ImageHelper::with(this->picture)->load(channel.logo);
    }

    this->setFavoriteIcon(FavoriteManager::get()->isFavorite(channel.url));
}

void RecyclingGridItemLiveVideoCard::loadPicture() {
    if (pictureLoaded) return;
    pictureLoaded = true;
    if (liveData.logo.rfind("http", 0) == 0)
        ImageHelper::with(this->picture)->load(ImageHelper::smallPoster(liveData.logo));
}

void RecyclingGridItemLiveVideoCard::releasePicture() {
    if (!pictureLoaded) return;
    pictureLoaded = false;
    ImageHelper::clear(this->picture);
}

void RecyclingGridItemLiveVideoCard::setPosterHeight(float height) { this->boxPic->setHeight(height); }

void RecyclingGridItemLiveVideoCard::showWatchState() {
    if (!posterLayout) return;  // only poster cards carry the watched mark and the progress bar
    // A series card stands for all of its episodes, so it shows neither; a movie or an episode does
    bool video       = liveData.type == 1 || (liveData.type == 2 && liveData.url.rfind("xtream-series://", 0) != 0);
    bool watched     = video && tsvitch::WatchedManager::isWatched(liveData.url);
    int64_t position = 0, duration = 0;
    bool started = video && tsvitch::PlaybackPositionManager::getProgress(liveData.url, position, duration);
    float part   = started ? static_cast<float>(position) / duration : watched ? 1.0f : -1.0f;
    this->svgWatched->setVisibility(watched ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (part >= 0) this->progressLine->setProgress(part);
    this->progressLine->setVisibility(part >= 0 ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
}

void RecyclingGridItemLiveVideoCard::refreshWatchStates(RecyclingGrid* grid) {
    if (!grid) return;
    for (auto* cell : grid->getGridItems())
        if (auto* card = dynamic_cast<RecyclingGridItemLiveVideoCard*>(cell)) card->showWatchState();
}

const tsvitch::LiveM3u8& RecyclingGridItemLiveVideoCard::getChannel() const { return this->liveData; }

void RecyclingGridItemLiveVideoCard::setFavoriteIcon(bool isFavorite) {
    this->svgFavoriteIcon->setVisibility(isFavorite ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
}

RecyclingGridItemLiveVideoCard* RecyclingGridItemLiveVideoCard::create() {
    return new RecyclingGridItemLiveVideoCard();
}

RecyclingGridItemLiveVideoCard* RecyclingGridItemLiveVideoCard::createRow() {
    return new RecyclingGridItemLiveVideoCard("xml/views/channel_row.xml");
}

RecyclingGridItemLiveVideoCard* RecyclingGridItemLiveVideoCard::createPoster() {
    return new RecyclingGridItemLiveVideoCard("xml/views/video_card_poster.xml");
}
