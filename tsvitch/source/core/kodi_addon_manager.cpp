#ifdef TSVITCH_KODI_ADDONS

#include "core/kodi_addon_manager.hpp"

#include <algorithm>
#include <filesystem>

#include "utils/config_helper.hpp"

namespace tsvitch {

namespace fs = std::filesystem;

KodiAddonManager& KodiAddonManager::instance() {
    static KodiAddonManager inst;
    return inst;
}

std::string KodiAddonManager::materializedHostDir() const {
    const fs::path resKodi = fs::path(std::string(BRLS_RESOURCES) + "kodi");
    const fs::path dstKodi = fs::path(ProgramConfig::instance().getConfigDir()) / "kodi";
    const fs::path dstHost = dstKodi / "host";
    std::error_code ec;
    if (!fs::exists(dstHost / "host.py", ec)) {
        fs::create_directories(dstHost, ec);
        fs::copy(resKodi / "host", dstHost,
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    }
    // The CPython stdlib ships as a zip (Switch build); materialize it next to
    // host/ so ensureInterpreter() can put it on module_search_paths.
    const fs::path zipSrc = resKodi / "python3.14.zip";
    const fs::path zipDst = dstKodi / "python3.14.zip";
    if (fs::exists(zipSrc, ec) && !fs::exists(zipDst, ec)) {
        fs::copy_file(zipSrc, zipDst, ec);
    }
    return dstHost.string();
}

std::string KodiAddonManager::pythonHostDir() const {
#ifdef __SWITCH__
    // romfs is read-only and CPython cannot reliably import from a "romfs:/"
    // path, so run the engine from a writable SD copy.
    return materializedHostDir();
#else
    return std::string(BRLS_RESOURCES) + "kodi/host";
#endif
}

std::string KodiAddonManager::addonsRoot() const {
    return (fs::path(ProgramConfig::instance().getConfigDir()) / "kodi" / "addons").string();
}

std::string KodiAddonManager::incomingDir() const {
    return (fs::path(ProgramConfig::instance().getConfigDir()) / "kodi" / "incoming").string();
}

std::string KodiAddonManager::profileDir(const std::string& addonId) const {
    return (fs::path(ProgramConfig::instance().getConfigDir()) / "kodi" / "profiles" / addonId).string();
}

void KodiAddonManager::ensureDirs() const {
    std::error_code ec;
    fs::create_directories(addonsRoot(), ec);
    fs::create_directories(incomingDir(), ec);
}

std::vector<KodiAddonMeta> KodiAddonManager::installed() const {
    ensureDirs();
    return kodiListAddons(pythonHostDir(), addonsRoot());
}

std::vector<std::string> KodiAddonManager::incomingZips() const {
    ensureDirs();
    std::vector<std::string> zips;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(incomingDir(), ec)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
        if (ext == ".zip") zips.push_back(entry.path().string());
    }
    std::sort(zips.begin(), zips.end());
    return zips;
}

KodiInstallResult KodiAddonManager::install(const std::string& zipPath) {
    ensureDirs();
    return kodiInstallAddon(pythonHostDir(), zipPath, addonsRoot());
}

bool KodiAddonManager::remove(const std::string& addonId) {
    if (addonId.empty() || addonId.find('/') != std::string::npos || addonId.find("..") != std::string::npos) {
        return false;
    }
    std::error_code ec;
    fs::path dir = fs::path(addonsRoot()) / addonId;
    fs::remove_all(dir, ec);
    return !fs::exists(dir, ec);
}

}  // namespace tsvitch

#endif  // TSVITCH_KODI_ADDONS
