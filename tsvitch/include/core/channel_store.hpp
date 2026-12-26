#pragma once

#include <string>

#include "api/tsvitch/result/home_live_result.h"

namespace tsvitch {

// Channel list saved as JSON (favorites and history). A damaged file is ignored instead of stopping the app.
LiveM3u8ListResult loadChannelList(const std::string& path);
bool saveChannelList(const std::string& path, const LiveM3u8ListResult& channels);

}  // namespace tsvitch
