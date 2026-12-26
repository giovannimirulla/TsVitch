#pragma once
#include <string>
#include <borealis/core/event.hpp>
#include "api/tsvitch/result/home_live_result.h"

class Intent {
public:

    static void openLive(const std::vector<tsvitch::LiveM3u8>& channelList, size_t index, std::function<void()> onClose);

    static void openSettings(std::function<void()> onClose = nullptr);

    static void openHint();

    static void openMain();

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
