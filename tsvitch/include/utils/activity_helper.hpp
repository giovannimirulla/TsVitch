#pragma once
#include <string>
#include <vector>
#include <borealis/core/event.hpp>
#include "api/tsvitch/result/home_live_result.h"
#include "api/tmdb.hpp"

class Intent {
public:

    static void openLive(const std::vector<tsvitch::LiveM3u8>& channelList, size_t index, std::function<void()> onClose);

    // The same for the episodes of a series, that the player shows with its title and category
    static void openEpisodes(const std::vector<tsvitch::LiveM3u8>& episodes, size_t index,
                             const tsvitch::LiveM3u8& series);

    // The page of a movie or a series, from where it is played: see tsvitch::hasDetails
    static void openDetails(const tsvitch::LiveM3u8& item, std::function<void()> onClose);

    // Every title of a Discover collection (a genre, a theme, a studio...) in a poster grid
    static void openDiscoverList(const std::string& collectionId, const std::string& title,
                                 std::function<void()> onClose = nullptr);

    // A title's trailer from YouTube in the app's player (the videos are tried in order)
    static void openTrailer(const std::string& title, const std::vector<tsvitch::TmdbVideo>& videos);

    // True once the app is closing: an activity's onClose must not run then (the screens below are gone)
    static bool isClosing();

    // Shows fullscreen a live channel that is already playing. On return the callback receives the last
    // channel and whether it is still playing.
    static void expandLive(const std::vector<tsvitch::LiveM3u8>& channelList, size_t index,
                           std::function<void(const tsvitch::LiveM3u8& channel, bool playing)> onReturn);

    static void openSettings(std::function<void()> onClose = nullptr);

    static void openHint();

    static void openMain();

    // Open a Kodi Python addon at its root route (experimental; only built when
    // TSVITCH_KODI_ADDONS is enabled — a no-op otherwise). pythonHostDir holds
    // host.py + kodi_shims; addonDir is the installed addon; profileDir is where
    // it keeps its settings/cache.
    static void openKodiAddonRoot(const std::string& addonDir, const std::string& pythonHostDir,
                                  const std::string& profileDir, const std::string& title);

    // The "Kodi Add-ons" screen: installed addons + install from a .zip
    // (experimental; only built when TSVITCH_KODI_ADDONS is enabled).
    static void openKodiAddonsScreen();

    static void _registerFullscreen(brls::Activity* activity);
};

#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
#define ALLOW_FULLSCREEN
#endif

#ifdef ALLOW_FULLSCREEN
#define registerFullscreen(activity) Intent::_registerFullscreen(activity)
#else
#define registerFullscreen(activity) (void)activity
#endif

// Struttura per i dati Xtream
struct XtreamData {
    std::string url;
    std::string username;
    std::string password;
};

// Evento globale per notificare il cambio M3U8
inline brls::Event<> OnM3U8UrlChanged;

// Evento globale per notificare il cambio modalità IPTV
inline brls::Event<> OnIPTVModeChanged;
// Evento globale per notificare il cambio Xtream
inline brls::Event<XtreamData> OnXtreamChanged;
