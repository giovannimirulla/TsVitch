#pragma once

#ifdef TSVITCH_KODI_ADDONS

#include <string>
#include <vector>

#include "core/kodi_addon_host.hpp"

namespace tsvitch {

// Owns where Kodi addons live on disk and wraps install / inventory. Addons are
// installed under <configDir>/kodi/addons/<id>; their per-addon data (settings,
// cache) under <configDir>/kodi/profiles/<id>. The Python engine that runs them
// ships in the app resources (<resources>/kodi/host).
class KodiAddonManager {
public:
    static KodiAddonManager& instance();

    // <resources>/kodi/host — holds host.py and kodi_shims/.
    std::string pythonHostDir() const;
    // <configDir>/kodi/addons — the install root.
    std::string addonsRoot() const;
    // <configDir>/kodi/incoming — drop .zip files here to install them.
    std::string incomingDir() const;
    // Per-addon data dir (created on demand by the host).
    std::string profileDir(const std::string& addonId) const;

    // Addons currently installed.
    std::vector<KodiAddonMeta> installed() const;

    // .zip files waiting in incomingDir().
    std::vector<std::string> incomingZips() const;

    // Install a .zip (absolute path) into addonsRoot().
    KodiInstallResult install(const std::string& zipPath);

    // Remove an installed addon (its folder). Returns true if it is gone after.
    bool remove(const std::string& addonId);

private:
    KodiAddonManager() = default;
    void ensureDirs() const;
    // Switch only: copy the shipped engine from (read-only) romfs to a writable
    // SD path once, because CPython cannot reliably import from a "romfs:/" path.
    std::string materializedHostDir() const;
};

}  // namespace tsvitch

#endif  // TSVITCH_KODI_ADDONS
