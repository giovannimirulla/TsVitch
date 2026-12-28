#pragma once

#include <borealis/core/bind.hpp>
#include <borealis/core/box.hpp>
#include <functional>
#include <memory>
#include <vector>

#include "core/epg_parser.hpp"
#include "tsvitch/result/home_live_result.h"
#include "utils/event_helper.hpp"

namespace brls {
class Label;
class ProgressSpinner;
}  // namespace brls
class SVGImage;

// Small player shown next to the channel list. It draws the only player of the app, so the fullscreen
// player can take the stream over, and give it back, without connecting to the server again.
class LivePreview : public brls::Box {
public:
    LivePreview();
    ~LivePreview() override;

    static brls::View* create();

    void play(const tsvitch::LiveM3u8& channel);
    void stop();

    // No channel was chosen, or it was stopped
    bool isEmpty() const { return channel.url.empty(); }

    // The channel is on air here, or is being opened: it can be expanded
    bool isShowing(const tsvitch::LiveM3u8& channel) const;

    // Back from the fullscreen player, that may have moved to another channel
    void resume(const tsvitch::LiveM3u8& channel, bool playing);

    void setOnExpand(std::function<void()> callback) { onExpand = std::move(callback); }

    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;

private:
    enum class State { IDLE, LOADING, PLAYING, FAILED };

    void onMpvEvent(MpvEventEnum event);
    void setState(State value);
    void setChannel(const tsvitch::LiveM3u8& value);
    void createProgrammeRows();
    void showProgrammes(const std::vector<tsvitch::Programme>& guide);

    State state = State::IDLE;
    tsvitch::LiveM3u8 channel;
    std::function<void()> onExpand;
    std::vector<brls::Label*> programmeRows;
    MPVEvent::Subscription mpvSubscription;
    // Changes at every channel and expires with the view: late answers of the guide are ignored
    std::shared_ptr<int> requestToken = std::make_shared<int>(0);

    BRLS_BIND(brls::Box, screen, "live/preview/screen");
    BRLS_BIND(brls::ProgressSpinner, spinner, "live/preview/loading");
    BRLS_BIND(SVGImage, icon, "live/preview/icon");
    BRLS_BIND(brls::Label, message, "live/preview/message");
    BRLS_BIND(brls::Label, title, "live/preview/title");
    BRLS_BIND(brls::Box, programmes, "live/preview/programmes");
};
