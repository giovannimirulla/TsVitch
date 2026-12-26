#pragma once

#include <functional>
#include <string>

namespace tsvitch {

using ErrorCallback = std::function<void(const std::string&, int code)>;

#define CLIENT tsvitch::TsVitchClient

// Optional TsVitch backend, available in builds made with a SERVER_URL. It only receives the anonymous
// user id, language, platform and app version: never the playlist or the IPTV account.
class TsVitchClient {
public:
    static bool isConfigured();

    // Registers this installation, or checks in when it is already registered
    static void check_in();

    // The callback runs on the UI thread, with an empty URL when there is nothing to show
    static void get_ad(std::function<void(const std::string& url)> callback);
};
}  // namespace tsvitch
