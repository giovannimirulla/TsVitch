#pragma once

#include "api/tsvitch/result/home_live_result.h"

namespace tsvitch {

// Connects the download manager to the app (proxy, notifications) and resumes unfinished downloads
void initDownloads();

// Queues a movie or an episode and tells the user the outcome
void startChannelDownload(const LiveM3u8& channel);

}  // namespace tsvitch
