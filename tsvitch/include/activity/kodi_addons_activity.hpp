#pragma once

#ifdef TSVITCH_KODI_ADDONS

#include <borealis/core/activity.hpp>
#include <borealis/core/bind.hpp>

namespace brls {
class Box;
class Label;
}

/// The "Kodi Add-ons" screen: lists installed addons (launch / remove) and the
/// .zip files waiting in the incoming folder (install). Experimental; only
/// built when TSVITCH_KODI_ADDONS is enabled.
class KodiAddonsActivity : public brls::Activity {
public:
    CONTENT_FROM_XML_RES("activity/kodi_addons.xml");

    KodiAddonsActivity() = default;

    void onContentAvailable() override;

private:
    void populate();

    BRLS_BIND(brls::Box, root, "kodi/addons/root");
    BRLS_BIND(brls::Label, titleLabel, "kodi/addons/title");
    BRLS_BIND(brls::Label, hintLabel, "kodi/addons/hint");
    BRLS_BIND(brls::Box, list, "kodi/addons/list");
};

#endif  // TSVITCH_KODI_ADDONS
