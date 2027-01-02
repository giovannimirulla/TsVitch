#ifdef TSVITCH_KODI_ADDONS

#include "core/kodi_addon_manager.hpp"

#include <algorithm>
#include <filesystem>

#ifdef __SWITCH__
#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>
#endif

#include "utils/config_helper.hpp"

namespace tsvitch {

namespace fs = std::filesystem;

#ifdef __SWITCH__
namespace {
// std::filesystem cannot read the romfs:/ devoptab reliably on Switch: its
// directory_iterator and copy_file silently produce empty/partial results (the
// engine ends up with a 0-byte python3.14.zip and a host/ missing host.py, so
// CPython never initializes). POSIX opendir/readdir/stdio do work on romfs, so
// materialize the engine to the writable SD with plain byte copies.
bool rawCopyFile(const std::string& src, const std::string& dst) {
    FILE* in = std::fopen(src.c_str(), "rb");
    if (in == nullptr) return false;
    FILE* out = std::fopen(dst.c_str(), "wb");
    if (out == nullptr) {
        std::fclose(in);
        return false;
    }
    char buf[64 * 1024];
    size_t n;
    bool ok = true;
    while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) {
        if (std::fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    if (std::ferror(in) != 0) ok = false;
    std::fclose(in);
    std::fclose(out);
    return ok;
}

bool rawCopyTree(const std::string& src, const std::string& dst) {
    ::mkdir(dst.c_str(), 0777);
    DIR* d = ::opendir(src.c_str());
    if (d == nullptr) return false;
    bool ok = true;
    struct dirent* e;
    while ((e = ::readdir(d)) != nullptr) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        std::string s = src + "/" + name;
        std::string t = dst + "/" + name;
        struct stat st {};
        if (::stat(s.c_str(), &st) != 0) {
            ok = false;
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (!rawCopyTree(s, t)) ok = false;
        } else if (!rawCopyFile(s, t)) {
            ok = false;
        }
    }
    ::closedir(d);
    return ok;
}
}  // namespace
#endif

KodiAddonManager& KodiAddonManager::instance() {
    static KodiAddonManager inst;
    return inst;
}

std::string KodiAddonManager::materializedHostDir() const {
    const fs::path resKodi = fs::path(std::string(BRLS_RESOURCES) + "kodi");
    const fs::path dstKodi = fs::path(ProgramConfig::instance().getConfigDir()) / "kodi";
    const fs::path dstHost = dstKodi / "host";
    const fs::path zipDst  = dstKodi / "python3.14.zip";
    std::error_code ec;
    fs::create_directories(dstKodi, ec);
#ifdef __SWITCH__
    // Re-materialize when host.py or a non-empty stdlib zip is missing. This also
    // self-heals a profile left broken by an earlier std::filesystem copy (which
    // produced a 0-byte zip and a host/ without host.py). The destination is on
    // the SD, where std::filesystem works; only the romfs:/ reads use POSIX I/O.
    const bool hostOk = fs::exists(dstHost / "host.py", ec);
    const bool zipOk  = fs::exists(zipDst, ec) && fs::file_size(zipDst, ec) > 0;
    if (!hostOk) {
        fs::remove_all(dstHost, ec);
        rawCopyTree((resKodi / "host").string(), dstHost.string());
    }
    if (!zipOk) {
        rawCopyFile((resKodi / "python3.14.zip").string(), zipDst.string());
    }
#else
    if (!fs::exists(dstHost / "host.py", ec)) {
        fs::create_directories(dstHost, ec);
        fs::copy(resKodi / "host", dstHost,
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    }
    // The CPython stdlib ships as a zip (Switch build); materialize it next to
    // host/ so ensureInterpreter() can put it on module_search_paths.
    const fs::path zipSrc = resKodi / "python3.14.zip";
    if (fs::exists(zipSrc, ec) && !fs::exists(zipDst, ec)) {
        fs::copy_file(zipSrc, zipDst, ec);
    }
#endif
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
