#include "view/support_view.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/thread.hpp>
#include <borealis/views/dialog.hpp>

#ifdef __linux__
#include <borealis/platforms/desktop/steam_deck.hpp>
#endif

#include "utils/config_helper.hpp"
#include "utils/number_helper.hpp"

using namespace brls::literals;

static const char* DONATION_URL = "https://ko-fi.com/giovannimirulla";

static constexpr int FIRST_REMINDER_LAUNCHES = 3;
static constexpr int REMINDER_LAUNCHES       = 10;
static constexpr int REMINDER_SECONDS        = 30 * 24 * 3600;
static constexpr int NEVER                   = -1;

SupportView::SupportView() { this->inflateFromXMLRes("xml/views/support_view.xml"); }

brls::View* SupportView::create() { return new SupportView(); }

static bool canOpenBrowser() {
#if defined(__SWITCH__) || defined(__PSV__) || defined(PS4)
    return false;
#elif defined(__linux__) && !defined(__ANDROID__)
    return !brls::isSteamDeck();
#else
    return true;
#endif
}

static brls::Dialog* createDialog() {
    auto* container = new brls::Box(brls::Axis::COLUMN);
    container->setPadding(20, 20, 20, 20);
    container->addView(new SupportView());
    auto* dialog = new brls::Dialog(container);
    if (canOpenBrowser())
        dialog->addButton("tsvitch/support/donate"_i18n,
                          []() { brls::Application::getPlatform()->openBrowser(DONATION_URL); });
    return dialog;
}

void SupportView::openDialog() {
    auto* dialog = createDialog();
    dialog->addButton("hints/ok"_i18n, []() {});
    dialog->open();
}

void SupportView::remind() {
    auto& config   = ProgramConfig::instance();
    const int last = config.getSettingItem(SettingItem::SUPPORT_LAST_SHOWN, 0);
    if (last == NEVER) return;

    const int now      = (int)tsvitch::getUnixTime();
    const int launches = config.getSettingItem(SettingItem::SUPPORT_LAUNCHES, 0) + 1;
    config.setSettingItem(SettingItem::SUPPORT_LAUNCHES, launches);
    if (last == 0 ? launches < FIRST_REMINDER_LAUNCHES
                  : launches < REMINDER_LAUNCHES || now - last < REMINDER_SECONDS)
        return;

    brls::delay(2500, []() {
        // Not over the player, the settings or another message: it will be for the next launch
        if (brls::Application::getActivitiesStack().size() != 1) return;
        auto& config = ProgramConfig::instance();
        config.setSettingItem(SettingItem::SUPPORT_LAUNCHES, 0);
        config.setSettingItem(SettingItem::SUPPORT_LAST_SHOWN, (int)tsvitch::getUnixTime());
        auto* dialog = createDialog();
        dialog->addButton("tsvitch/support/later"_i18n, []() {});
        dialog->addButton("tsvitch/support/never"_i18n,
                          []() { ProgramConfig::instance().setSettingItem(SettingItem::SUPPORT_LAST_SHOWN, NEVER); });
        dialog->open();
    });
}
