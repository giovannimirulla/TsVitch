#include "view/video_card.hpp"
#include "view/svg_image.hpp"
#include "utils/number_helper.hpp"
#include "utils/image_helper.hpp"
#include "core/FavoriteManager.hpp"
#include <pystring.h>

using namespace brls::literals;

void BaseVideoCard::prepareForReuse() { this->picture->setImageFromRes("pictures/video-card-bg.png"); }

void BaseVideoCard::cacheForReuse() { ImageHelper::clear(this->picture); }

RecyclingGridItemLiveVideoCard::RecyclingGridItemLiveVideoCard(const std::string& layout) {
    this->inflateFromXMLRes(layout);
}

RecyclingGridItemLiveVideoCard::~RecyclingGridItemLiveVideoCard() { ImageHelper::clear(this->picture); }

void RecyclingGridItemLiveVideoCard::setChannel(const tsvitch::LiveM3u8& channel) {
    this->liveData = channel;
    this->labelGroup->setText(channel.groupTitle);
    if (this->labelGroup->getVisibility() != brls::Visibility::GONE)
        this->boxHint->setVisibility(channel.groupTitle.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    this->labelTitle->setText(channel.title);
    this->labelChno->setText(channel.chno);
    this->boxChno->setVisibility(channel.chno.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    if (channel.logo.rfind("http", 0) == 0) ImageHelper::with(this->picture)->load(channel.logo);
    this->setFavoriteIcon(FavoriteManager::get()->isFavorite(channel.url));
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
