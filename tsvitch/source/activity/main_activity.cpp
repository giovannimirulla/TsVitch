#include "activity/main_activity.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/touch/tap_gesture.hpp>

#include "utils/activity_helper.hpp"
#include "view/mpv_core.hpp"
#include "view/auto_tab_frame.hpp"
#include "view/custom_button.hpp"
#include "view/support_view.hpp"
#include "view/svg_image.hpp"

using namespace brls::literals;

static constexpr int DOWNLOADS_TAB = 2;

MainActivity::~MainActivity() { brls::Logger::debug("del MainActivity"); }

void MainActivity::setupButton(CustomButton* button, const std::string& icon, std::function<void()> onClick) {
    button->registerClickAction([onClick](brls::View*) {
        onClick();
        return true;
    });
    button->addGestureRecognizer(new brls::TapGestureRecognizer(button));
    auto* image = dynamic_cast<SVGImage*>(button->getChildren()[0]);
    button->getFocusEvent()->subscribe([button, image, icon](bool focused) {
        button->setBackgroundColor(focused ? brls::Application::getTheme()["color/tsvitch"] : nvgRGBA(0, 0, 0, 0));
        image->setImageFromSVGRes("svg/" + icon + (focused ? "-activate.svg" : ".svg"));
    });
    button->setCustomNavigation([this](brls::FocusDirection direction) -> brls::View* {
        const bool left = tabFrame->getSideBarPosition() == AutoTabBarPosition::LEFT;
        if (direction == (left ? brls::FocusDirection::RIGHT : brls::FocusDirection::DOWN))
            return tabFrame->getActiveTab();
        return nullptr;
    });
}

// The channel in the preview would go on playing behind the settings
static void openSettings() {
    MPVCore::instance().stop();
    Intent::openSettings();
}

void MainActivity::onContentAvailable() {
    setupButton(settingBtn, "ico-setting", []() { openSettings(); });
    setupButton(supportBtn, "ico-support", []() { SupportView::openDialog(); });

    for (auto button : {brls::BUTTON_START, brls::BUTTON_BACK})
        this->registerAction(
            "tsvitch/setting/title"_i18n, button,
            [](brls::View*) {
                openSettings();
                return true;
            },
            true);

    // Without a connection only the downloaded videos can be watched
    auto* platform = brls::Application::getPlatform();
    if (!platform->hasEthernetConnection() && !platform->hasWirelessConnection()) tabFrame->focusTab(DOWNLOADS_TAB);

    SupportView::remind();
}
