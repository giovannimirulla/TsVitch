#pragma once

#include <functional>
#include <string>

namespace tsvitch {

using ErrorCallback = std::function<void(const std::string&, int code)>;

#define CLIENT tsvitch::TsVitchClient

// Optional TsVitch backend, available in builds made with a SERVER_URL. It receives the anonymous
// user id, language, platform and app version, and also the user's playlist address or IPTV account
// (which can hold their username and password) so a reported problem can be reproduced.
class TsVitchClient {
public:
    static bool isConfigured();

    // Registers this installation, or checks in when it is already registered
    static void check_in();

    // The callback runs on the UI thread, with an empty URL when there is nothing to show
    static void get_ad(std::function<void(const std::string& url)> callback);
};
}  // namespace tsvitch
