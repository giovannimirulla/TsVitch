#pragma once

#include <string>

#include "api/tsvitch/result/home_live_result.h"

namespace tsvitch {

/// Starts the download of a movie or episode and keeps the user informed
/// (progress overlay, completion and error notifications).
/// Live streams and series placeholders are refused with an explanation.
void startChannelDownloadWithUi(const LiveM3u8& channel);

}  // namespace tsvitch
