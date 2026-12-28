#include "view/live_preview.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/touch/tap_gesture.hpp>
#include <borealis/views/label.hpp>
#include <borealis/views/progress_spinner.hpp>
#include <ctime>

#include "api/playlist_client.hpp"
#include "view/mpv_core.hpp"
#include "view/svg_image.hpp"
#include "view/video_backdrop.hpp"

using namespace brls::literals;

static constexpr size_t PROGRAMME_ROWS       = 6;
static constexpr float PROGRAMME_FONT_SIZE  = 18;
static constexpr float PROGRAMME_ROW_MARGIN = 5;

static std::string formatProgramme(const tsvitch::Programme& programme) {
    const std::time_t start = programme.start;
    char time[16];
    std::strftime(time, sizeof(time), "%H:%M", std::localtime(&start));
    return std::string(time) + "  " + programme.title;
}

LivePreview::LivePreview() {
    this->inflateFromXMLRes("xml/views/live_preview.xml");
    this->createProgrammeRows();
    screen->addGestureRecognizer(new brls::TapGestureRecognizer(screen, [this]() {
        if (onExpand && !channel.url.empty()) onExpand();
    }));
    mpvSubscription = MPVCore::instance().getEvent()->subscribe([this](MpvEventEnum event) { this->onMpvEvent(event); });
}

LivePreview::~LivePreview() {
    MPVCore::instance().getEvent()->unsubscribe(mpvSubscription);
    this->stop();
}

brls::View* LivePreview::create() { return new LivePreview(); }

void LivePreview::play(const tsvitch::LiveM3u8& value) {
    setChannel(value);
    setState(State::LOADING);
    MPVCore::instance().setUrl(value.url);
}

void LivePreview::stop() {
    if (channel.url.empty()) return;
    setChannel({});
    setState(State::IDLE);
    MPVCore::instance().stop();
}

bool LivePreview::isShowing(const tsvitch::LiveM3u8& value) const {
    return !channel.url.empty() && channel.url == value.url && (state == State::LOADING || state == State::PLAYING);
}

void LivePreview::resume(const tsvitch::LiveM3u8& value, bool playing) {
    // The state was kept up to date by the events received while the player was fullscreen
    if (state == State::FAILED) {
        setChannel(value);
        return;
    }
    if (!playing || state == State::IDLE) {
        play(value);
        return;
    }
    if (channel.url != value.url) setChannel(value);
    if (MPVCore::instance().isPaused()) MPVCore::instance().resume();
}

void LivePreview::setChannel(const tsvitch::LiveM3u8& value) {
    const int id = ++*requestToken;
    channel      = value;
    title->setText(channel.title);
    showProgrammes({});
    if (channel.url.empty()) return;

    std::weak_ptr<int> token = requestToken;
    tsvitch::fetchProgrammes(channel, [this, token, id](const std::vector<tsvitch::Programme>& guide) {
        auto current = token.lock();
        if (!current || *current != id) return;
        showProgrammes(guide);
    });
}

void LivePreview::createProgrammeRows() {
    for (size_t i = 0; i < PROGRAMME_ROWS; i++) {
        auto* row = new brls::Label();
        row->setWidthPercentage(100);
        row->setSingleLine(true);
        row->setFontSize(PROGRAMME_FONT_SIZE);
        row->setMarginTop(PROGRAMME_ROW_MARGIN);
        programmes->addView(row);
        programmeRows.push_back(row);
    }
}

void LivePreview::showProgrammes(const std::vector<tsvitch::Programme>& guide) {
    const long long time = std::time(nullptr);
    const auto upcoming  = tsvitch::upcomingProgrammes(guide, time, programmeRows.size());
    auto theme           = brls::Application::getTheme();
    for (size_t i = 0; i < programmeRows.size(); i++) {
        const bool filled = i < upcoming.size();
        const bool onAir  = filled && upcoming[i].start <= time;
        programmeRows[i]->setText(filled ? formatProgramme(upcoming[i]) : "");
        programmeRows[i]->setTextColor(theme.getColor(onAir ? "brls/text" : "font/grey"));
    }
}

void LivePreview::setState(State value) {
    state = value;
    icon->setVisibility(state == State::IDLE ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    spinner->setVisibility(state == State::LOADING ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    message->setVisibility(state == State::FAILED ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (state == State::FAILED) message->setText("hints/live_error"_i18n);
}

void LivePreview::onMpvEvent(MpvEventEnum event) {
    if (channel.url.empty()) return;  // the player is being used by someone else
    switch (event) {
        case MpvEventEnum::START_FILE:
        case MpvEventEnum::LOADING_START:
            setState(State::LOADING);
            break;
        case MpvEventEnum::LOADING_END:
            // Also sent for a stream that has not started yet
            if (state == State::LOADING && !MPVCore::instance().isStopped()) setState(State::PLAYING);
            break;
        case MpvEventEnum::MPV_STOP:
            setState(State::IDLE);
            break;
        case MpvEventEnum::MPV_FILE_ERROR:
            setState(State::FAILED);
            break;
        default:
            break;
    }
}

void LivePreview::draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
                       brls::FrameContext* ctx) {
    const auto area = screen->getFrame();
    if (state == State::PLAYING) VideoBackdrop::request(area);
    if (state == State::PLAYING && VideoBackdrop::isReady()) {
        // The interface is painted over the video at the end of the frame: no background here
        MPVCore::instance().draw(area, this->getAlpha(), false);
    } else {
        nvgBeginPath(vg);
        nvgFillColor(vg, a(nvgRGB(0, 0, 0)));
        nvgRect(vg, area.getMinX(), area.getMinY(), area.getWidth(), area.getHeight());
        nvgFill(vg);
    }
    brls::Box::draw(vg, x, y, width, height, style, ctx);
}
