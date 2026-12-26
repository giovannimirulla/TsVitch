#pragma once

#include <borealis/core/activity.hpp>
#include <borealis/core/bind.hpp>

class CustomButton;
class AutoTabFrame;

class MainActivity : public brls::Activity {
public:
    CONTENT_FROM_XML_RES("activity/main.xml");

    void onContentAvailable() override;

    ~MainActivity() override;

private:
    void setupButton(CustomButton* button, const std::string& icon, std::function<void()> onClick);

    BRLS_BIND(CustomButton, settingBtn, "main/setting");
    BRLS_BIND(CustomButton, supportBtn, "main/support");
    BRLS_BIND(AutoTabFrame, tabFrame, "main/tabFrame");
};
