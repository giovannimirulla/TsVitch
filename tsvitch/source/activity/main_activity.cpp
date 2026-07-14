/*
    Copyright 2020-2021 natinusala

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#include <borealis/core/touch/tap_gesture.hpp>

#include "activity/main_activity.hpp"
#include "utils/activity_helper.hpp"
#include "utils/dialog_helper.hpp"
#include "utils/config_helper.hpp"
#include "view/custom_button.hpp"
#include "view/auto_tab_frame.hpp"
#include "view/svg_image.hpp"

MainActivity::MainActivity() {
    brls::Logger::info("MainActivity constructor called");
}

MainActivity::~MainActivity() { brls::Logger::debug("del MainActivity"); }

void MainActivity::onContentAvailable() {
    brls::Logger::info("MainActivity::onContentAvailable() called");

    // Keep the tabs grouped at the top and push only the last item (Settings) to the
    // bottom, isolated. Movies/Series now live inside the Home hub, not as separate tabs.
    if (this->tabFrame.getView()) {
        auto* sidebar = this->tabFrame->getSidebar();
        if (sidebar) {
            auto& children = sidebar->getChildren();
            if (children.size() > 1) {
                auto* spacer = new brls::Box();
                spacer->setGrow(1.0f);
                spacer->setVisibility(brls::Visibility::VISIBLE);
                sidebar->addView(spacer, children.size() - 1);  // right before Settings (last item)
                brls::Logger::info("MainActivity: spacer inserted before Settings");
            }
        }
    }

    // Controlla la connettività internet
    bool hasInternet = brls::Application::getPlatform()->hasEthernetConnection() || 
                      brls::Application::getPlatform()->hasWirelessConnection();
    
    if (!hasInternet) {
        brls::Logger::info("No internet connection detected, navigating to Downloads tab");
        // Se non c'è internet, vai direttamente al tab Downloads (indice 2)
        if (this->tabFrame) {
            this->tabFrame->focusTab(2); // Assumendo che Downloads sia il 3° tab (indice 2)
        }
    }
    
    // Intercetta il tab Settings per aprire le impostazioni
    if (this->settingBtn.getView()) {
        brls::Logger::info("MainActivity: setting up Settings tab");
        
        // Quando il tab Settings riceve il focus, apri immediatamente le impostazioni
        this->settingBtn->getFocusEvent()->subscribe([this](bool focused) {
            if (focused) {
                // Se dobbiamo saltare il prossimo focus (dopo la chiusura delle impostazioni)
                if (this->skipNextSettingsFocus) {
                    brls::Logger::info("MainActivity: skipping focus after settings close");
                    this->skipNextSettingsFocus = false;
                    // Forza focus su Home per ripristinare contenuto e stato attivo
                    if (this->tabFrame.getView()) {
                        auto* home     = this->tabFrame->getItem(0);
                        auto* settings = this->settingBtn.getView();

                        if (home) {
                            this->tabFrame->focusTab(0);  // trigga onFocusGained e setActive del gruppo
                            home->setActive(true);
                        }
                        if (settings) settings->setActive(false);

                        this->tabFrame->invalidate();
                    }
                    return;
                }
                
                brls::Logger::info("MainActivity: Settings tab focused, opening settings");
                
                // Imposta il flag prima di aprire le impostazioni
                this->isReturningFromSettings = true;
                
                // Apri le impostazioni
                Intent::openSettings([this]() {
                    brls::Logger::info("Settings closed");
                    // Alla chiusura, salta il prossimo focus su Settings e porta il focus su Home
                    this->skipNextSettingsFocus = true;
                    if (this->tabFrame.getView()) {
                        auto* home     = this->tabFrame->getItem(0);
                        auto* settings = this->settingBtn.getView();

                        if (home) {
                            this->tabFrame->focusTab(0);  // trigga onFocusGained e setActive del gruppo
                            home->setActive(true);
                        }
                        if (settings) settings->setActive(false);

                        this->tabFrame->invalidate();
                    }
                });
            }
        });
    }
    
    this->registerAction(
        "Settings", brls::ControllerButton::BUTTON_BACK,
        [this](brls::View* view) -> bool {
            this->isReturningFromSettings = true;
            Intent::openSettings([this]() { this->skipNextSettingsFocus = true; });
            return true;
        },
        true);

    this->registerAction(
        "Settings", brls::ControllerButton::BUTTON_START,
        [this](brls::View* view) -> bool {
            this->isReturningFromSettings = true;
            Intent::openSettings([this]() { this->skipNextSettingsFocus = true; });
            return true;
        },
        true);
}

void MainActivity::resetSettingIcon() {
    // No longer needed since Settings is now a regular tab
}

void MainActivity::willAppear(bool resetState) {
    brls::Activity::willAppear(resetState);

    if (this->isReturningFromSettings && this->tabFrame.getView()) {
        auto* home     = this->tabFrame->getItem(0);
        auto* settings = this->settingBtn.getView();

        if (home) {
            this->tabFrame->focusTab(0);
            home->setActive(true);
        }
        if (settings) settings->setActive(false);

        this->tabFrame->invalidate();
    }

    this->isReturningFromSettings = false;
    this->skipNextSettingsFocus   = false;
}