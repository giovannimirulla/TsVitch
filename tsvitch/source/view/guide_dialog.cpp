#include "view/guide_dialog.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/touch/tap_gesture.hpp>
#include <borealis/views/label.hpp>
#include <borealis/views/scrolling_frame.hpp>
#include <ctime>
#include <utility>

#include "view/text_box.hpp"

using namespace brls::literals;

static constexpr size_t MAX_PROGRAMMES = 30;
static constexpr float PANEL_HEIGHT    = 560;  // once there is something to list

class GuideRow : public brls::Box {
public:
    GuideRow(const tsvitch::Programme& programme, bool onAir, std::function<void()> onFocus)
        : onFocus(std::move(onFocus)) {
        this->inflateFromXMLRes("xml/views/guide_row.xml");
        time->setText(tsvitch::formatPeriod(programme));
        title->setText(programme.title);
        if (onAir) now->setVisibility(brls::Visibility::VISIBLE);
    }

    void onFocusGained() override {
        Box::onFocusGained();
        onFocus();
    }

private:
    std::function<void()> onFocus;

    BRLS_BIND(brls::Label, time, "guide/row/time");
    BRLS_BIND(brls::Label, title, "guide/row/title");
    BRLS_BIND(brls::Box, now, "guide/row/now");
};

GuideDialog::GuideDialog(const std::string& channel) {
    this->inflateFromXMLRes("xml/views/guide_dialog.xml");
    title->setText("tsvitch/player/guide/open"_i18n + "  •  " + channel);
    this->registerAction("hints/back"_i18n, brls::BUTTON_B, [this](...) {
        this->close();
        return true;
    });
    outside->addGestureRecognizer(new brls::TapGestureRecognizer(outside, [this]() { this->close(); }));
}

GuideDialog::~GuideDialog() { notifyClosed(); }

void GuideDialog::setProgrammes(const std::vector<tsvitch::Programme>& programmes) {
    const long long now = std::time(nullptr);
    const auto upcoming = tsvitch::upcomingProgrammes(programmes, now, MAX_PROGRAMMES);
    if (upcoming.empty() || !rows->getChildren().empty()) return;

    for (const auto& programme : upcoming)
        rows->addView(new GuideRow(programme, programme.start <= now, [this, text = programme.description]() {
            description->setText(text);
        }));
    panel->setHeight(PANEL_HEIGHT);
    empty->setVisibility(brls::Visibility::GONE);
    frame->setVisibility(brls::Visibility::VISIBLE);
    description->setVisibility(brls::Visibility::VISIBLE);

    // The panel holds the focus only while there are no rows
    const bool focused = panel->isFocused();
    panel->setFocusable(false);
    if (focused) brls::Application::giveFocus(rows);
}

void GuideDialog::close() {
    notifyClosed();
    brls::Application::popActivity(brls::TransitionAnimation::NONE);
}

void GuideDialog::notifyClosed() {
    if (auto callback = std::exchange(onClose, nullptr)) callback();
}
