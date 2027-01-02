#pragma once

#ifdef TSVITCH_KODI_ADDONS

#include <functional>
#include <memory>
#include <string>

#include <borealis/core/activity.hpp>
#include <borealis/core/bind.hpp>

namespace brls {
class Box;
class Label;
}
class RecyclingGrid;

namespace tsvitch {
class KodiAddonHost;
}

/// Browses one route of a Kodi Python addon: shows the directory items the
/// addon produced, follows folders into child screens, and plays resolved URLs
/// through the normal TsVitch player. Child screens share the same embedded
/// interpreter (one KodiAddonHost per addon).
class KodiAddonActivity : public brls::Activity {
public:
    CONTENT_FROM_XML_RES("activity/kodi_addon.xml");

    KodiAddonActivity(std::shared_ptr<tsvitch::KodiAddonHost> host, std::string route, std::string title);
    ~KodiAddonActivity() override;

    void onContentAvailable() override;

private:
    void load();

    std::shared_ptr<tsvitch::KodiAddonHost> host;
    std::string route;
    std::string title;
    // Guards async callbacks: set false on destruction so a late result is dropped.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    BRLS_BIND(brls::Box, root, "kodi/addon/root");
    BRLS_BIND(brls::Label, titleLabel, "kodi/addon/title");
    BRLS_BIND(RecyclingGrid, grid, "kodi/addon/grid");
};

#endif  // TSVITCH_KODI_ADDONS
