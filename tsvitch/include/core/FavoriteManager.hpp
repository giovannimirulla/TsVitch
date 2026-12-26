#pragma once

#include <string>
#include <unordered_set>

#include "api/tsvitch/result/home_live_result.h"

class FavoriteManager {
public:
    explicit FavoriteManager(std::string file);

    static FavoriteManager* get();

    void toggle(const tsvitch::LiveM3u8& channel);
    bool isFavorite(const std::string& url) const { return urls.count(url) > 0; }
    const tsvitch::LiveM3u8ListResult& getFavorites() const { return channels; }

private:
    std::string file;
    tsvitch::LiveM3u8ListResult channels;
    std::unordered_set<std::string> urls;
};
