// Experimental: host for Kodi *Python* plugin addons inside TsVitch.
//
// The whole feature is compiled only when TSVITCH_KODI_ADDONS is defined
// (CMake option, OFF by default, desktop-only; it needs Python3 dev). When the
// option is off this header is empty and nothing links against CPython.
//
// The heavy lifting lives in Python (tools/kodi_addon_host/host.py + the
// clean-room kodi_shims). This C++ class embeds CPython, asks host.py to run an
// addon route, and parses the JSON it returns into plain structs. No Kodi
// source is used; only the public addon API is reimplemented, in Python.
#pragma once

#ifdef TSVITCH_KODI_ADDONS

#include <map>
#include <string>
#include <vector>

namespace tsvitch {

// One entry an addon produced for a directory listing.
struct KodiListItem {
    std::string url;       // plugin:// route to follow, or a media URL
    std::string label;
    bool isFolder = false;
    std::map<std::string, std::string> art;         // e.g. "thumb", "icon"
    std::map<std::string, std::string> properties;  // e.g. inputstream.*
    std::string mimetype;
};

// Result of running a route: either a directory listing (items) or, on a play
// route, a resolved stream (resolved* fields).
struct KodiRunResult {
    bool ok = false;               // false if the addon raised / host failed
    std::string error;             // Python traceback when !ok
    std::string content;           // e.g. "videos"
    std::vector<KodiListItem> items;
    bool hasResolved = false;
    std::string resolvedUrl;
    std::map<std::string, std::string> resolvedProperties;
    std::string resolvedMimeType;
};

// Metadata of an installed addon, read from its addon.xml.
struct KodiAddonMeta {
    std::string id;
    std::string name;
    std::string version;
    std::string path;      // absolute install path
    std::string provides;  // e.g. "video", "audio", "video audio"
};

struct KodiInstallResult {
    bool ok = false;
    std::string error;
    KodiAddonMeta meta;
};

// Install a Kodi addon .zip into destRoot/<addon id> (unzip + validation happen
// in the embedded Python via zipfile). Returns the installed addon's meta.
KodiInstallResult kodiInstallAddon(const std::string& pythonHostDir, const std::string& zipPath,
                                   const std::string& destRoot);

// List the addons installed under destRoot (each a folder with an addon.xml).
std::vector<KodiAddonMeta> kodiListAddons(const std::string& pythonHostDir, const std::string& destRoot);

class KodiAddonHost {
public:
    // pythonHostDir: folder containing host.py and kodi_shims/
    // addonDir:      the installed addon (folder with addon.xml + default.py)
    // profileDir:    where the addon keeps its settings/cache (created if absent)
    KodiAddonHost(std::string pythonHostDir, std::string addonDir, std::string profileDir);
    ~KodiAddonHost();

    // Run a route and return the raw JSON string host.py produced. Does not
    // depend on a JSON library; useful for logging and for the standalone test.
    std::string runRouteJson(const std::string& route, int handle = 1);

    // Run a route and parse the JSON into a KodiRunResult.
    KodiRunResult runRoute(const std::string& route, int handle = 1);

    // True if the embedded interpreter is ready.
    bool ready() const { return ready_; }

private:
    std::string pythonHostDir_;
    std::string addonDir_;
    std::string profileDir_;
    bool ready_ = false;
    bool ownsInterpreter_ = false;
};

}  // namespace tsvitch

#endif  // TSVITCH_KODI_ADDONS
