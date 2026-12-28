

#pragma once

#include "view/recycling_grid.hpp"
#include "api/tsvitch/result/home_live_result.h" 

class SVGImage;

class BaseVideoCard : public RecyclingGridItem {
public:
    void prepareForReuse() override;

    void cacheForReuse() override;

protected:
    BRLS_BIND(brls::Image, picture, "video/card/picture");
};

class RecyclingGridItemLiveVideoCard : public BaseVideoCard {
public:
    // The layout can be a card or a row of a list: both have the same elements
    explicit RecyclingGridItemLiveVideoCard(const std::string& layout = "xml/views/video_card_live.xml");

    ~RecyclingGridItemLiveVideoCard() override;

    void setChannel(const tsvitch::LiveM3u8& channel);

    const tsvitch::LiveM3u8& getChannel() const;

    void setFavoriteIcon(bool isFavorite);

    static RecyclingGridItemLiveVideoCard* create();
    static RecyclingGridItemLiveVideoCard* createRow();

private:
    tsvitch::LiveM3u8 liveData;
    BRLS_BIND(brls::Label, labelTitle, "video/card/label/title");
    BRLS_BIND(brls::Label, labelGroup, "video/card/label/group");
    BRLS_BIND(brls::Label, labelChno, "video/card/label/chno");
    BRLS_BIND(brls::Box, boxChno, "video/card/chno_box");
    BRLS_BIND(brls::Box, boxPic, "video/card/pic_box");
    BRLS_BIND(brls::Box, boxHint, "video/card/hint");
    BRLS_BIND(SVGImage, svgFavoriteIcon, "video/card/ico/favorite");
};
