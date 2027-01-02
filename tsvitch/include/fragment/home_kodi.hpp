#pragma once

#ifdef TSVITCH_KODI_ADDONS

#include "view/auto_tab_frame.hpp"

namespace brls {
class Box;
class Label;
}

/// Home sidebar tab that lists the installed Kodi add-ons (launch / remove) and
/// the .zip files waiting in the incoming folder (install). Same content as the
/// standalone KodiAddonsActivity, surfaced as a first-class Home tab. Only built
/// when TSVITCH_KODI_ADDONS is enabled.
class HomeKodi : public AttachedView {
public:
    HomeKodi();

    void onCreate() override;
    void onShow() override;

    static brls::View* create();

private:
    void populate();

    BRLS_BIND(brls::Label, titleLabel, "home/kodi/title");
    BRLS_BIND(brls::Label, hintLabel, "home/kodi/hint");
    BRLS_BIND(brls::Box, list, "home/kodi/list");
};

#endif  // TSVITCH_KODI_ADDONS
