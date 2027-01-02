

#include "fragment/home_live.hpp"
#include "fragment/home_discover.hpp"
#include "fragment/home_channels.hpp"
#include "fragment/home_downloads.hpp"
#ifdef TSVITCH_KODI_ADDONS
#include "fragment/home_kodi.hpp"
#endif

#include "utils/config_helper.hpp"

#include "view/auto_tab_frame.hpp"
#include "view/live_preview.hpp"
#include "view/video_backdrop.hpp"
#include "view/video_view.hpp"
#include "view/user_info.hpp"
#include "view/text_box.hpp"
#include "view/qr_image.hpp"
#include "view/svg_image.hpp"
#include "view/progress_line.hpp"
#include "view/loading_ring.hpp"
#include "view/expandable_box.hpp"
#include "view/download_item_cell.hpp"

#include "view/recycling_grid.hpp"
#include "view/grid_dropdown.hpp"

#include "view/video_progress_slider.hpp"
#include "view/gallery_view.hpp"
#include "view/custom_button.hpp"
#include "view/animation_image.hpp"
#include "view/button_close.hpp"
#include "view/check_box.hpp"
#include "view/video_profile.hpp"
#include "view/selector_cell.hpp"
#include "view/hint_label.hpp"
#include "view/mpv_core.hpp"
#include "view/people_view.hpp"
#include "view/support_view.hpp"

#ifdef USE_LIBROMFS
#include <romfs/romfs.hpp>
#endif

// The letters of our translations that the main font does not have
void Register::initFonts() {
    for (const char* file : {"latin_ext.ttf", "hangul.otf"}) {
        const std::string path = std::string("font/") + file;
#ifdef USE_LIBROMFS
        auto& font        = romfs::get(path);
        const bool loaded = font.valid() && brls::Application::loadFontFromMemory(file, (void*)font.data(), font.size(), false);
#else
        const bool loaded = brls::Application::loadFontFromFile(file, std::string(BRLS_RESOURCES) + path);
#endif
        if (loaded)
            nvgAddFallbackFontId(brls::Application::getNVGContext(), brls::Application::getDefaultFont(),
                                 brls::Application::getFont(file));
    }
}

void Register::initCustomView() {
    brls::Application::registerXMLView("AutoTabFrame", AutoTabFrame::create);
    brls::Application::registerXMLView("RecyclingGrid", RecyclingGrid::create);
    brls::Application::registerXMLView("VideoView", VideoView::create);
    brls::Application::registerXMLView("LivePreview", LivePreview::create);
    brls::Application::registerXMLView("VideoBackdrop", VideoBackdrop::create);
    brls::Application::registerXMLView("VideoProfile", VideoProfile::create);
    brls::Application::registerXMLView("QRImage", QRImage::create);
    brls::Application::registerXMLView("SVGImage", SVGImage::create);
    brls::Application::registerXMLView("TextBox", TextBox::create);
    brls::Application::registerXMLView("ProgressLine", ProgressLine::create);
    brls::Application::registerXMLView("LoadingRing", LoadingRing::create);
    brls::Application::registerXMLView("ExpandableBox", ExpandableBox::create);
    brls::Application::registerXMLView("VideoProgressSlider", VideoProgressSlider::create);
    brls::Application::registerXMLView("GalleryView", GalleryView::create);
    brls::Application::registerXMLView("CustomButton", CustomButton::create);
    brls::Application::registerXMLView("HintLabel", HintLabel::create);
    brls::Application::registerXMLView("PeopleView", PeopleView::create);
    brls::Application::registerXMLView("SupportView", SupportView::create);

    brls::Application::registerXMLView("UserInfoView", UserInfoView::create);

    brls::Application::registerXMLView("ButtonClose", ButtonClose::create);
    brls::Application::registerXMLView("CheckBox", BiliCheckBox::create);
    brls::Application::registerXMLView("SelectorCell", TsVitchSelectorCell::create);
    brls::Application::registerXMLView("AnimationImage", AnimationImage::create);
    brls::Application::registerXMLView("DownloadItemCell", DownloadItemCell::create);

    brls::Application::registerXMLView("HomeLive", HomeLive::create);
    brls::Application::registerXMLView("HomeDiscover", HomeDiscover::create);
    brls::Application::registerXMLView("HomeHistory", HomeHistory::create);
    brls::Application::registerXMLView("HomeFavorites", HomeFavorites::create);
    brls::Application::registerXMLView("HomeDownloads", HomeDownloads::create);
#ifdef TSVITCH_KODI_ADDONS
    brls::Application::registerXMLView("HomeKodi", HomeKodi::create);
#endif
}

// The palette of Almind: orange leads, cream and ink carry the content
static const NVGcolor ORANGE       = nvgRGB(255, 98, 1);
static const NVGcolor ORANGE_DARK  = nvgRGB(190, 62, 0);     // text on a light surface
static const NVGcolor ORANGE_LIGHT = nvgRGB(255, 146, 77);  // text on a dark surface
static const NVGcolor INK          = nvgRGB(18, 22, 25);
static const NVGcolor CREAM        = nvgRGB(255, 248, 236);
static const NVGcolor WHITE        = nvgRGB(255, 255, 255);

struct ThemeColor {
    const char* name;
    NVGcolor light, dark;
};

void Register::initCustomTheme() {
    static const ThemeColor colors[] = {
        // Ours
        {"color/tsvitch", ORANGE, ORANGE},
        {"color/on_tsvitch", WHITE, WHITE},
        {"color/ink", INK, INK},
        {"color/grey_1", WHITE, nvgRGB(30, 36, 41)},  // surface of buttons, cards and side bars
        {"color/grey_3", nvgRGBA(18, 22, 25, 14), nvgRGBA(255, 255, 255, 24)},
        {"color/grey_4", nvgRGBA(18, 22, 25, 14), nvgRGBA(255, 255, 255, 14)},
        {"color/line", nvgRGB(234, 223, 207), nvgRGB(49, 58, 65)},
        {"color/tint", nvgRGB(255, 230, 214), nvgRGB(64, 36, 20)},
        {"color/link", ORANGE_DARK, ORANGE_LIGHT},
        {"color/tip/red", nvgRGB(250, 88, 87), nvgRGB(211, 63, 64)},
        {"font/tint", ORANGE_DARK, ORANGE_LIGHT},
        {"font/grey", nvgRGB(106, 113, 119), nvgRGB(154, 163, 170)},
        {"captioned_image/caption", ORANGE_DARK, ORANGE_LIGHT},
        // Borealis
        {"brls/clear", CREAM, INK},
        {"brls/background", CREAM, INK},
        {"brls/text", INK, CREAM},
        {"brls/text_disabled", nvgRGB(122, 129, 135), nvgRGB(122, 131, 138)},
        {"brls/click_pulse", nvgRGBA(255, 98, 1, 38), nvgRGBA(255, 98, 1, 56)},
        {"brls/accent", ORANGE_DARK, ORANGE_LIGHT},
        {"brls/highlight/background", WHITE, nvgRGB(38, 45, 51)},
        {"brls/highlight/color1", ORANGE, ORANGE},
        {"brls/highlight/color2", nvgRGB(255, 176, 120), nvgRGB(255, 176, 120)},
        {"brls/applet_frame/separator", nvgRGB(234, 223, 207), nvgRGB(49, 58, 65)},
        {"brls/sidebar/background", WHITE, nvgRGB(30, 36, 41)},
        {"brls/sidebar/active_item", ORANGE, ORANGE},
        {"brls/sidebar/separator", nvgRGB(234, 223, 207), nvgRGB(49, 58, 65)},
        {"brls/header/border", nvgRGB(234, 223, 207), nvgRGB(49, 58, 65)},
        {"brls/header/rectangle", ORANGE, ORANGE},
        {"brls/header/subtitle", nvgRGB(106, 113, 119), nvgRGB(154, 163, 170)},
        {"brls/button/primary_enabled_background", ORANGE, ORANGE},
        {"brls/button/primary_enabled_text", INK, INK},
        {"brls/button/default_enabled_background", WHITE, nvgRGB(38, 45, 51)},
        {"brls/button/default_disabled_background", WHITE, nvgRGB(38, 45, 51)},
        {"brls/button/highlight_enabled_text", ORANGE_DARK, ORANGE_LIGHT},
        {"brls/button/highlight_disabled_text", ORANGE_DARK, ORANGE_LIGHT},
        {"brls/list/listItem_value_color", ORANGE_DARK, ORANGE_LIGHT},
        {"brls/slider/line_filled", ORANGE, ORANGE},
        {"brls/spinner/bar_color", nvgRGBA(255, 98, 1, 110), nvgRGBA(255, 98, 1, 140)},
    };
    for (const auto& color : colors) {
        brls::Theme::getLightTheme().addColor(color.name, color.light);
        brls::Theme::getDarkTheme().addColor(color.name, color.dark);
    }
}

void Register::initCustomStyle() {
    brls::getStyle().addMetric("brls/animations/highlight", 200);
    brls::getStyle().addMetric("brls/highlight/corner_radius", 12);
    brls::getStyle().addMetric("brls/button/corner_radius", 24);

    if (brls::Application::ORIGINAL_WINDOW_HEIGHT == 544) {
        brls::getStyle().addMetric("tsvitch/grid/span/5", 4);
        brls::getStyle().addMetric("tsvitch/grid/span/4", 3);
        brls::getStyle().addMetric("tsvitch/grid/span/3", 2);
        brls::getStyle().addMetric("tsvitch/grid/span/2", 2);
        brls::getStyle().addMetric("tsvitch/player/width", 600);
        brls::getStyle().addMetric("tsvitch/player/bottom/font", 10);
        brls::getStyle().addMetric("tsvitch/comment/level/x", 30);
        brls::getStyle().addMetric("tsvitch/margin/20", 10);
        brls::getStyle().addMetric("tsvitch/about/qr", 150);
        brls::getStyle().addMetric("tsvitch/about/speech/width", 420);
        brls::getStyle().addMetric("tsvitch/about/speech/header", 495);
        brls::getStyle().addMetric("tsvitch/tab_frame/content_padding_top_bottom", 20);
        brls::getStyle().addMetric("tsvitch/mine/num", 18);
        brls::getStyle().addMetric("tsvitch/mine/type", 12);
        brls::getStyle().addMetric("tsvitch/setting/about/bottom", 0);
        brls::getStyle().addMetric("tsvitch/dynamic/video/card/padding", 10);
        brls::getStyle().addMetric("brls/tab_frame/content_padding_sides", 30);
    } else {
        switch (brls::Application::ORIGINAL_WINDOW_HEIGHT) {
            case 1080:
                brls::getStyle().addMetric("tsvitch/grid/span/5", 7);
                brls::getStyle().addMetric("tsvitch/grid/span/4", 6);
                brls::getStyle().addMetric("tsvitch/grid/span/3", 5);
                brls::getStyle().addMetric("tsvitch/grid/span/2", 4);
                break;
            case 900:
                brls::getStyle().addMetric("tsvitch/grid/span/5", 6);
                brls::getStyle().addMetric("tsvitch/grid/span/4", 5);
                brls::getStyle().addMetric("tsvitch/grid/span/3", 4);
                brls::getStyle().addMetric("tsvitch/grid/span/2", 3);
                break;
            case 720:
            default:
                brls::getStyle().addMetric("tsvitch/grid/span/5", 5);
                brls::getStyle().addMetric("tsvitch/grid/span/4", 4);
                brls::getStyle().addMetric("tsvitch/grid/span/3", 3);
                brls::getStyle().addMetric("tsvitch/grid/span/2", 2);
        }
        brls::getStyle().addMetric("tsvitch/player/width", brls::Application::ORIGINAL_WINDOW_WIDTH - 480);
        brls::getStyle().addMetric("tsvitch/player/bottom/font", 13);
        brls::getStyle().addMetric("tsvitch/comment/level/x", 45);
        brls::getStyle().addMetric("tsvitch/margin/20", 20);
        brls::getStyle().addMetric("tsvitch/about/qr", 200);
        brls::getStyle().addMetric("tsvitch/about/speech/width", 660);
        brls::getStyle().addMetric("tsvitch/about/speech/header", 760);
        brls::getStyle().addMetric("tsvitch/tab_frame/content_padding_top_bottom", 42);
        brls::getStyle().addMetric("tsvitch/mine/num", 24);
        brls::getStyle().addMetric("tsvitch/mine/type", 16);
        brls::getStyle().addMetric("tsvitch/setting/about/bottom", 50);
        brls::getStyle().addMetric("tsvitch/dynamic/video/card/padding", 20);
    }
}
