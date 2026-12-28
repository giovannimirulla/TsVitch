#include "view/video_backdrop.hpp"

#include "view/mpv_core.hpp"

brls::View* VideoBackdrop::create() { return new VideoBackdrop(); }

void VideoBackdrop::request(brls::Rect value) {
    area      = value;
    requested = true;
}

bool VideoBackdrop::isReady() { return !MPVCore::PAINTS_WHOLE_WINDOW || painted; }

void VideoBackdrop::draw(NVGcontext* vg, float, float, float, float, brls::Style, brls::FrameContext*) {
    painted   = requested;
    requested = false;
    if (painted && MPVCore::PAINTS_WHOLE_WINDOW) MPVCore::paintAround(vg, area);
}
