#include "tsvitch.h"

#include <borealis/core/application.hpp>
#include <borealis/core/thread.hpp>

#include "config/server_config.h"
#include "tsvitch/util/http.hpp"
#include "utils/config_helper.hpp"

namespace tsvitch {

// Nothing waits for the backend, but an ad that it sends after this time is lost
static constexpr int BACKEND_TIMEOUT = 8000;

bool TsVitchClient::isConfigured() { return SERVER_URL_VALUE[0] != '\0'; }

// Calls a backend function; the callback gets the parsed answer, or null when it failed, on a worker thread
static void call(const std::string& function, std::function<void(const nlohmann::json&)> callback) {
    nlohmann::json body = {{"language", brls::Application::getLocale()},
                           {"platform", APPVersion::instance().getPlatform()},
                           {"app_version", APPVersion::instance().git_tag}};
    std::string userId  = ProgramConfig::instance().getDeviceID();
    if (!userId.empty()) body["user_id"] = userId;

    // The user's playlist or IPTV account, so the developer can reproduce a problem the user reports.
    // These can contain the user's username and password.
    std::string m3u8 = ProgramConfig::instance().getM3U8Url();
    if (!m3u8.empty()) body["m3u8_url"] = m3u8;
    std::string xtreamServer = ProgramConfig::instance().getXtreamServerUrl();
    if (!xtreamServer.empty()) {
        body["xtream_server"]   = xtreamServer;
        body["xtream_username"] = ProgramConfig::instance().getXtreamUsername();
        body["xtream_password"] = ProgramConfig::instance().getXtreamPassword();
    }

    cpr::Header headers      = HTTP::HEADERS;
    headers["Content-Type"]  = "application/json";
    headers["Authorization"] = std::string("Bearer ") + SERVER_TOKEN_VALUE;
    cpr::PostCallback(
        [function, callback](const cpr::Response& r) {
            brls::Logger::info("Backend {}: {} {}", function, r.status_code, r.error.message);
            nlohmann::json answer;
            if (r.status_code == 200) answer = nlohmann::json::parse(r.text, nullptr, false);
            callback(answer.is_object() ? answer : nlohmann::json());
        },
        cpr::Url{std::string(SERVER_URL_VALUE) + "/functions/v1/" + function}, cpr::Body{body.dump()}, headers,
        cpr::Timeout{BACKEND_TIMEOUT}, HTTP::PROXIES, CPR_SSL);
}

void TsVitchClient::check_in() {
    if (!isConfigured()) return;
    if (!ProgramConfig::instance().getDeviceID().empty()) {
        call("check-user", [](const nlohmann::json&) {});
        return;
    }
    call("register-user", [](const nlohmann::json& answer) {
        if (!answer.contains("user_id") || !answer["user_id"].is_string()) return;
        std::string userId = answer["user_id"].get<std::string>();
        brls::sync([userId]() { ProgramConfig::instance().setDeviceID(userId); });
    });
}

void TsVitchClient::get_ad(std::function<void(const std::string&)> callback) {
    if (!isConfigured() || ProgramConfig::instance().getDeviceID().empty()) {
        callback("");
        return;
    }
    call("get-ad", [callback](const nlohmann::json& answer) {
        std::string url;
        if (answer.contains("ad") && answer["ad"].is_object() && answer["ad"].contains("url") &&
            answer["ad"]["url"].is_string())
            url = answer["ad"]["url"].get<std::string>();
        brls::sync([callback, url]() { callback(url); });
    });
}

}  // namespace tsvitch
