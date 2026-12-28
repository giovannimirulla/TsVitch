#pragma once

#include <borealis/core/view.hpp>

// Without a framebuffer of its own (deko3d, Direct3D 11, OpenGL 2) mpv paints the whole window, under the
// interface. Around a small video the background has to be painted again, before anything else is drawn:
// this view must be the first one of the activity that shows the video.
class VideoBackdrop : public brls::View {
public:
    static brls::View* create();

    // Asks for the background around the given area in the next frame
    static void request(brls::Rect area);
    // Whether the video can be drawn in this frame without spoiling the interface
    static bool isReady();

    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;

private:
    inline static brls::Rect area;
    inline static bool requested = false;
    inline static bool painted   = false;
};
