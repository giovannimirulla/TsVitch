#pragma once

#include <string>

#include "api/tsvitch/result/home_live_result.h"

class HistoryManager {
public:
    explicit HistoryManager(std::string file);

    static HistoryManager* get();

    void add(const tsvitch::LiveM3u8& channel);
    // Most recent first
    const tsvitch::LiveM3u8ListResult& recent() const { return channels; }

    // Removes the single entry with this url
    void remove(const std::string& url);
    // Removes the entries of the given type (0=live, 1=movie, 2=series)
    void clearByType(int type);
    void clearAll();

private:
    static constexpr size_t MAX_ITEMS = 40;

    std::string file;
    tsvitch::LiveM3u8ListResult channels;
};
