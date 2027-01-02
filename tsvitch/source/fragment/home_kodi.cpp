#ifdef TSVITCH_KODI_ADDONS

#include "fragment/home_kodi.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/box.hpp>
#include <borealis/core/i18n.hpp>
#include <borealis/core/logger.hpp>
#include <borealis/views/cells/cell_detail.hpp>
#include <borealis/views/dialog.hpp>
#include <borealis/views/header.hpp>
#include <borealis/views/label.hpp>

#include "core/kodi_addon_manager.hpp"
#include "utils/activity_helper.hpp"

using namespace brls::literals;

namespace {

std::string baseName(const std::string& path) {
    auto slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

brls::Header* header(const std::string& text) {
    auto* h = new brls::Header();
    h->setTitle(text);
    return h;
}

}  // namespace

HomeKodi::HomeKodi() { this->inflateFromXMLRes("xml/fragment/home_kodi.xml"); }

void HomeKodi::onCreate() {
    titleLabel->setText("tsvitch/kodi/title"_i18n);
    hintLabel->setText(brls::getStr("tsvitch/kodi/incoming_hint",
                                    tsvitch::KodiAddonManager::instance().incomingDir()));
    this->populate();
}

void HomeKodi::onShow() {
    AttachedView::onShow();
    this->populate();
}

void HomeKodi::populate() {
    auto& mgr = tsvitch::KodiAddonManager::instance();
    list->clearViews();

    // --- installed addons ---
    list->addView(header("tsvitch/kodi/installed"_i18n));
    auto installed = mgr.installed();
    if (installed.empty()) {
        auto* none = new brls::DetailCell();
        none->setText("tsvitch/kodi/none"_i18n);
        list->addView(none);
    } else {
        for (const auto& meta : installed) {
            auto* cell              = new brls::DetailCell();
            const std::string shown = meta.name.empty() ? meta.id : meta.name;
            cell->setText(shown);
            cell->setDetailText(meta.version);
            const std::string id   = meta.id;
            const std::string path = meta.path;
            cell->registerClickAction([this, id, path, shown](brls::View*) {
                auto* dialog = new brls::Dialog(shown);
                dialog->addButton("tsvitch/kodi/launch"_i18n, [id, path, shown]() {
                    auto& m = tsvitch::KodiAddonManager::instance();
                    Intent::openKodiAddonRoot(path, m.pythonHostDir(), m.profileDir(id), shown);
                });
                dialog->addButton("tsvitch/kodi/remove"_i18n, [this, id, shown]() {
                    if (tsvitch::KodiAddonManager::instance().remove(id)) {
                        brls::Application::notify(brls::getStr("tsvitch/kodi/removed", shown));
                    }
                    this->populate();
                });
                dialog->open();
                return true;
            });
            list->addView(cell);
        }
    }

    // --- install from the incoming folder ---
    list->addView(header("tsvitch/kodi/incoming"_i18n));
    auto zips = mgr.incomingZips();
    if (zips.empty()) {
        auto* none = new brls::DetailCell();
        none->setText("tsvitch/kodi/incoming_none"_i18n);
        list->addView(none);
    } else {
        for (const auto& zip : zips) {
            auto* cell = new brls::DetailCell();
            cell->setText(baseName(zip));
            cell->registerClickAction([this, zip](brls::View*) {
                auto result = tsvitch::KodiAddonManager::instance().install(zip);
                if (result.ok) {
                    const std::string shown = result.meta.name.empty() ? result.meta.id : result.meta.name;
                    brls::Application::notify(brls::getStr("tsvitch/kodi/install_ok", shown));
                } else {
                    brls::Application::notify("tsvitch/kodi/install_failed"_i18n);
                    brls::Logger::error("Kodi addon install failed: {}", result.error);
                }
                this->populate();
                return true;
            });
            list->addView(cell);
        }
    }

    brls::Application::giveFocus(list);
}

brls::View* HomeKodi::create() { return new HomeKodi(); }

#endif  // TSVITCH_KODI_ADDONS
