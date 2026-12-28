#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/epg_parser.hpp"
#include "core/playlist_parser.hpp"

// Network access to the configured playlist or Xtream account.
// Every callback runs on the UI thread; error messages are already localized.
namespace tsvitch {

using FetchError = std::function<void(const std::string& message)>;

bool isXtreamMode();
XtreamAccount currentXtreamAccount();

// Loads the channels of the configured source: contentType only matters with Xtream.
// The copy on disk is used while valid, unless forceRefresh is set.
void fetchPlaylist(int contentType, bool forceRefresh, std::function<void(Playlist)> callback, FetchError error);

void fetchCategories(int contentType, std::function<void(std::vector<std::string>)> callback, FetchError error);

// Whether there is something to show about a movie or a series before playing it
bool hasDetails(const LiveM3u8& item);

void fetchMovie(const LiveM3u8& movie, std::function<void(VodDetails)> callback, FetchError error);

void fetchSeries(const LiveM3u8& series, std::function<void(SeriesDetails)> callback, FetchError error);

// Checks the configured source; the message tells the result in both cases
void testSource(std::function<void(bool ok, const std::string& message)> callback);

// Checks that the internet can be reached with the configured proxy
void testProxy(std::function<void(bool ok, const std::string& message)> callback);

// Guide of the current playlist (XMLTV), given when the playlist is loaded
void setGuide(const Playlist& playlist);

using ProgrammesCallback = std::function<void(const std::vector<Programme>& programmes)>;

// Guide of a live channel, in no particular order; never called when there is no guide for it
void fetchProgrammes(const LiveM3u8& channel, ProgrammesCallback callback);

// What is on air on a live channel; never called when there is no guide for it
void fetchNowNext(const LiveM3u8& channel, std::function<void(NowNext)> callback);

}  // namespace tsvitch
