#pragma once

#include <borealis/core/box.hpp>
#include <memory>
#include <nlohmann/json.hpp>

// Wall of avatars and names downloaded from a JSON list, kept on disk for a day:
// contributors from the GitHub API, or the sponsors published in resources/kofi_sponsors.json (the copy in the app
// is shown when the published one is not available)
class PeopleView : public brls::Box {
public:
    PeopleView();

    static brls::View* create();

    void onLayout() override;

private:
    void load();
    void show(const nlohmann::json& people);
    void showMessage(const std::string& text);

    std::string url;
    std::string cacheName;
    std::string emptyMessage;
    std::string fallback;  // JSON list
    bool loaded                 = false;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};
