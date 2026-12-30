#pragma once

#include "view/recycling_grid.hpp"
#include "api/tsvitch/result/home_live_result.h"

class SVGImage;
class ProgressLine;

class BaseVideoCard : public RecyclingGridItem {
public:
    void prepareForReuse() override;

    void cacheForReuse() override;

protected:
    BRLS_BIND(brls::Image, picture, "video/card/picture");
};

class RecyclingGridItemLiveVideoCard : public BaseVideoCard {
public:
    // The layout can be a card, a row of a list, or a 2:3 poster (Discover): they share the same element ids
    explicit RecyclingGridItemLiveVideoCard(const std::string& layout = "xml/views/video_card_live.xml");

    ~RecyclingGridItemLiveVideoCard() override;

    // showGroup: the category tag under a channel (hidden when the list is one category already)
    // loadPicture: false leaves the picture for loadPicture() (poster shelves load it once they come near the screen)
    void setChannel(const tsvitch::LiveM3u8& channel, bool showGroup = true, bool loadPicture = true);

    // Poster shelves: load the picture when the card comes near the screen, free it when it is far away
    void loadPicture();
    void releasePicture();

    // Poster shelves: a smaller poster than in the grid
    void setPosterHeight(float height);

    const tsvitch::LiveM3u8& getChannel() const;

    void setFavoriteIcon(bool isFavorite);

    // Movies and episodes (poster cards): a check once watched, and a bar with how far they were played
    void showWatchState();

    // After a detail screen marked something: the poster cards on a grid show it without a reload
    static void refreshWatchStates(RecyclingGrid* grid);

    static RecyclingGridItemLiveVideoCard* create();
    static RecyclingGridItemLiveVideoCard* createRow();
    static RecyclingGridItemLiveVideoCard* createPoster();

private:
    tsvitch::LiveM3u8 liveData;
    bool posterLayout  = false;
    bool pictureLoaded = false;
    BRLS_BIND(brls::Label, labelTitle, "video/card/label/title");
    BRLS_BIND(brls::Label, labelGroup, "video/card/label/group");
    BRLS_BIND(brls::Label, labelChno, "video/card/label/chno");
    BRLS_BIND(brls::Box, boxChno, "video/card/chno_box");
    BRLS_BIND(brls::Box, boxPic, "video/card/pic_box");
    BRLS_BIND(brls::Box, boxHint, "video/card/hint");
    BRLS_BIND(SVGImage, svgFavoriteIcon, "video/card/ico/favorite");
    BRLS_BIND(SVGImage, svgWatched, "video/card/ico/watched");
    BRLS_BIND(ProgressLine, progressLine, "video/card/progress");
};
