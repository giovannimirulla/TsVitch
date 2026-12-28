#pragma once

#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

// TV guide parsing without any UI or network dependency, so it can be unit tested (see tests/).
namespace tsvitch {

struct Programme {
    long long start = 0;  // unix time
    long long stop  = 0;
    std::string title;
    std::string description = {};
};

// Longer descriptions are cut: a guide holds thousands of them, and only a few lines are shown
inline constexpr size_t MAX_DESCRIPTION_BYTES = 400;

struct NowNext {
    Programme now;  // empty title when unknown
    Programme next;
};

// Picks what is on air at the given time and what follows
NowNext findNowNext(const std::vector<Programme>& programmes, long long time);

// The programmes that are not over at the given time, in order, up to the limit
std::vector<Programme> upcomingProgrammes(std::vector<Programme> programmes, long long time, size_t limit);

// How much of the programme is over at the given time, from 0 to 1
float programmeProgress(const Programme& programme, long long time);

// Local time: "21:30", and "21:30 – 22:15"
std::string formatClock(long long time);
std::string formatPeriod(const Programme& programme);

// "20260131203000 +0100" -> unix time, 0 when malformed
long long parseXmltvTime(const std::string& text);

std::string decodeBase64(const std::string& text);

// Response of player_api.php?action=get_simple_data_table, or get_short_epg
std::vector<Programme> parseXtreamEpg(const std::string& body);

// Reads an XMLTV document in chunks and keeps only the programmes of the wanted channels that
// overlap the given period. Guides are often larger than the memory available on a Switch.
class XmltvReader {
public:
    XmltvReader(std::unordered_set<std::string> channels, long long from, long long to)
        : channels(std::move(channels)), from(from), to(to) {}

    void feed(std::string_view chunk);

    std::map<std::string, std::vector<Programme>> programmes;

private:
    void readProgramme(std::string_view element);

    std::unordered_set<std::string> channels;
    long long from, to;
    std::string buffer;
};

}  // namespace tsvitch
