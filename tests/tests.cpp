// Unit tests for the parts of TsVitch that need neither a UI nor a network connection.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "core/channel_cache.hpp"
#include "core/channel_groups.hpp"
#include "core/epg_parser.hpp"
#include "core/playlist_parser.hpp"
#include "utils/file_helper.hpp"
#include "utils/version_compare.hpp"

using namespace tsvitch;

static int failures = 0;

template <typename A, typename B>
static void equal(const A& actual, const B& expected, int line) {
    if (actual == expected) return;
    std::cerr << "tests.cpp:" << line << ": got '" << actual << "', expected '" << expected << "'\n";
    failures++;
}
#define EQUAL(actual, expected) ::equal(actual, expected, __LINE__)

static void testM3u() {
    auto list = parseM3u(
        "\xEF\xBB\xBF#EXTM3U x-tvg-url=\"http://epg/guide.xml.gz,http://epg/b.xml\"\r\n"
        "#EXTINF:-1 tvg-id=\"rai1\" tvg-chno=\"1\" tvg-logo=\"http://l/1.png\" group-title=\"News;Italy\",Rai 1\r\n"
        "http://s/live/1.m3u8\r\n"
        "\r\n"
        "#EXTINF:-1 tvg-name=\"a, b\" group-title=\"Kids, Family\",Hello, World\n"
        "#EXTVLCOPT:http-user-agent=x\n"
        "http://s/2.ts\n"
        "#EXTINF:0,Film   \t one\n"
        "#EXTGRP:Cinema\n"
        "http://s/movie/u/p/3.mkv?token=1\n"
        "#EXTINF:-1 tvg-id=last,No quotes\n"
        "http://s/4");
    EQUAL(list.epgUrl, "http://epg/guide.xml.gz");
    EQUAL(list.channels.size(), 4u);
    if (list.channels.size() != 4) return;
    EQUAL(list.channels[0].id, "rai1");
    EQUAL(list.channels[0].chno, "1");
    EQUAL(list.channels[0].logo, "http://l/1.png");
    EQUAL(list.channels[0].groupTitle, "News Italy");
    EQUAL(list.channels[0].title, "Rai 1");
    EQUAL(list.channels[0].url, "http://s/live/1.m3u8");
    EQUAL(list.channels[1].title, "Hello, World");
    EQUAL(list.channels[1].groupTitle, "Kids, Family");
    EQUAL(list.channels[1].type, int(CONTENT_LIVE));
    EQUAL(list.channels[2].title, "Film one");
    EQUAL(list.channels[2].groupTitle, "Cinema");
    EQUAL(list.channels[2].type, int(CONTENT_MOVIE));
    EQUAL(list.channels[3].id, "last");
    EQUAL(list.channels[3].title, "No quotes");

    EQUAL(parseM3u("").channels.size(), 0u);
    EQUAL(parseM3u("<html>\n<body>404</body>").channels.size(), 0u);
    EQUAL(parseM3u("#EXTINF:-1 tvg-id=\"broken,Title\nhttp://a").channels.size(), 1u);
    EQUAL(parseM3u("#EXTINF:").channels.size(), 0u);
    EQUAL(parseM3u("#EXTINF:-1 a=\nhttp://a").channels.size(), 1u);
}

static void testXtream() {
    XtreamAccount account{"http://host:80/", "us er", "p&ss"};
    EQUAL(account.apiUrl("get_series"), "http://host:80/player_api.php?username=us%20er&password=p%26ss&action=get_series");

    auto categories = parseXtreamCategories(
        R"([{"category_id":"1","category_name":"News"},{"category_id":2,"category_name":"Films"},{"category_id":null,"category_name":"x"},3])");
    EQUAL(categories.size(), 2u);
    EQUAL(categories["2"], "Films");
    EQUAL(parseXtreamCategories("<html>").size(), 0u);

    LiveM3u8ListResult items;
    EQUAL(parseXtreamItems(R"([
        {"num":1,"name":"A","stream_id":10,"stream_icon":"i","category_id":"1","category_ids":[1,2]},
        {"num":"2","name":"B","stream_id":"11","stream_icon":null,"category_id":null,"nested":{"name":"no","stream_id":9}},
        {"name":"no id"}, 5, {"stream_id":12,"name":""}])",
                           CONTENT_LIVE, account, categories, items),
          true);
    EQUAL(items.size(), 2u);
    if (items.size() == 2) {
        EQUAL(items[0].groupTitle, "News");
        EQUAL(items[0].chno, "1");
        EQUAL(items[0].url, "http://host:80/live/us%20er/p%26ss/10.ts");
        EQUAL(items[1].title, "B");
        EQUAL(items[1].id, "11");
        EQUAL(items[1].groupTitle, "");
    }

    items.clear();
    parseXtreamItems(R"([{"name":"M","stream_id":1,"category_id":2,"container_extension":"mkv"},{"name":"N","stream_id":2}])",
                     CONTENT_MOVIE, account, categories, items);
    EQUAL(items[0].url, "http://host:80/movie/us%20er/p%26ss/1.mkv");
    EQUAL(items[0].type, int(CONTENT_MOVIE));
    EQUAL(items[1].url, "http://host:80/movie/us%20er/p%26ss/2.mp4");

    items.clear();
    parseXtreamItems(R"({"1":{"name":"S","series_id":7,"cover":"c"}})", CONTENT_SERIES, account, categories, items);
    EQUAL(items.size(), 1u);
    EQUAL(items[0].url, "xtream-series://7");
    EQUAL(items[0].logo, "c");

    items.clear();
    EQUAL(parseXtreamItems("[{\"name\":", CONTENT_LIVE, account, categories, items), false);
    EQUAL(parseXtreamItems("{\"user_info\":{\"auth\":0}}", CONTENT_LIVE, account, categories, items), true);
    EQUAL(items.size(), 0u);
}

static void testTrim() {
    // A saved password was found with a line break at the end
    EQUAL(trim("secret\n"), "secret");
    EQUAL(trim(" \t\r\nsecret \r\n"), "secret");
    EQUAL(trim("two  words"), "two  words");
    EQUAL(trim("secret"), "secret");
    EQUAL(trim(" \n"), "");
    EQUAL(trim(""), "");
}

static void testMovieDetails() {
    VodDetails movie;
    EQUAL(parseXtreamMovie(R"({"info":{"movie_image":"http://i/1.jpg","genre":"Terror / Crime","plot":" Two\n lines ",
        "cast":"A, B","director":"C","rating":"8.378","releasedate":"2024-07-10","duration":"01:41:00","duration_secs":6060},
        "movie_data":{"stream_id":1}})",
                           movie),
          true);
    EQUAL(movie.cover, "http://i/1.jpg");
    EQUAL(movie.genre, "Terror / Crime");
    EQUAL(movie.plot, "Two lines");
    EQUAL(movie.cast, "A, B");
    EQUAL(movie.director, "C");
    EQUAL(movie.rating, "8.4");
    EQUAL(movie.year, "2024");
    EQUAL(movie.duration, "01:41:00");

    // Other names of the same fields, and values that mean nothing
    movie = {};
    EQUAL(parseXtreamMovie(R"({"info":{"cover_big":"b","description":"d","actors":"a","rating":0,"release_date":"",
        "year":1999,"duration":"00:00:00","duration_secs":5025}})",
                           movie),
          true);
    EQUAL(movie.cover, "b");
    EQUAL(movie.plot, "d");
    EQUAL(movie.cast, "a");
    EQUAL(movie.rating, "");
    EQUAL(movie.year, "1999");
    EQUAL(movie.duration, "01:23:45");

    movie = {};
    EQUAL(parseXtreamMovie(R"({"info":{"rating":"N/A","releasedate":"soon","duration":"","duration_secs":0}})", movie), true);
    EQUAL(movie.rating, "");
    EQUAL(movie.year, "");
    EQUAL(movie.duration, "");

    // A movie without details has an empty list in place of the object
    EQUAL(parseXtreamMovie(R"({"info":[],"movie_data":{}})", movie), true);
    EQUAL(movie.plot, "");
    EQUAL(parseXtreamMovie("<html>", movie), false);
    EQUAL(parseXtreamMovie("[]", movie), false);
}

static void testIsXtreamMovie() {
    XtreamAccount account{"http://h", "u", "p"};
    LiveM3u8 movie;
    movie.id  = "7";
    movie.url = "http://h/movie/u/p/7.mkv";
    EQUAL(isXtreamMovie(movie, account), true);
    EQUAL(isXtreamMovie(movie, {"http://other", "u", "p"}), false);
    EQUAL(isXtreamMovie(movie, {}), false);
    movie.url = "http://h/movie/u/p/71.mkv";
    EQUAL(isXtreamMovie(movie, account), false);
    movie.url = "file:///downloads/7.mkv";
    EQUAL(isXtreamMovie(movie, account), false);
    movie.id  = "";
    movie.url = "http://h/movie/u/p/.mkv";
    EQUAL(isXtreamMovie(movie, account), false);
}

static void testSeriesDetails() {
    XtreamAccount account{"http://h", "u", "p"};
    LiveM3u8 item;
    item.logo = "logo";
    SeriesDetails series;
    EQUAL(parseXtreamSeries(R"({"info":{"cover":"","plot":"About","releaseDate":"2005-03-27","rating":"8"},
        "seasons":[{"season_number":3}],"episodes":{
        "10":[{"id":"5","title":"Ten","season":10,"container_extension":"mp4",
               "info":{"movie_image":"http://i/5.jpg","duration":"00:43:00"}}],
        "2":[{"id":6,"episode_num":1,"title":"","info":[]},{"title":"no id"}], "3":[]}})",
                            account, item, "Season", series),
          true);
    EQUAL(series.about.plot, "About");
    EQUAL(series.about.year, "2005");
    EQUAL(series.about.rating, "8.0");
    EQUAL(series.seasons.size(), 2u);
    if (series.seasons.size() == 2) {
        const auto& second = series.seasons[0].second;
        const auto& tenth  = series.seasons[1].second;
        EQUAL(series.seasons[0].first, "Season 2");
        EQUAL(second.size(), 1u);
        EQUAL(second[0].title, "Season 2 - 1");
        EQUAL(second[0].logo, "logo");
        EQUAL(second[0].url, "http://h/series/u/p/6.mkv");
        EQUAL(series.seasons[1].first, "Season 10");
        EQUAL(tenth[0].url, "http://h/series/u/p/5.mp4");
        EQUAL(tenth[0].logo, "http://i/5.jpg");
    }
    EQUAL(series.durations["5"], "00:43:00");
    EQUAL(series.durations.count("6"), 0u);

    series = {};
    EQUAL(parseXtreamSeries(R"({"episodes":[[{"id":"1"}],[{"id":"2"}]]})", account, item, "S", series), true);
    EQUAL(series.seasons.size(), 2u);
    series = {};
    EQUAL(parseXtreamSeries(R"({"episodes":null})", account, item, "S", series), true);
    EQUAL(parseXtreamSeries("[]", account, item, "S", series), false);
    EQUAL(series.seasons.size(), 0u);
}

static void testRedact() {
    EQUAL(redactUrl("http://h:80/get.php?username=a&password=b"), "http://h:80/***");
    EQUAL(redactUrl("http://a:b@h/live/a/b/1.ts"), "http://***@h/***");
    EQUAL(redactUrl("https://h"), "https://h");
    EQUAL(redactUrl("secret"), "***");
}

static void testEpg() {
    EQUAL(parseXmltvTime("19700102000000 +0000"), 86400);
    EQUAL(parseXmltvTime("20240229120000 +0100"), 1709204400);
    EQUAL(parseXmltvTime("20240229120000"), 1709208000);
    EQUAL(parseXmltvTime("202402291200 -0130"), 1709213400);
    EQUAL(parseXmltvTime("bad"), 0);
    EQUAL(decodeBase64("Q2lhbyE="), "Ciao!");

    std::string xml =
        "<?xml version=\"1.0\"?><tv><channel id=\"a\"><display-name>A</display-name></channel>"
        "<programme start=\"20240229110000 +0000\" stop=\"20240229120000 +0000\" channel=\"a\"><title lang=\"it\">TG &amp; Meteo &#232;</title></programme>"
        "<programme start=\"20240229120000 +0000\" stop=\"20240229130000 +0000\" channel=\"a\"><title><![CDATA[Film <1>]]></title></programme>"
        "<programme start=\"20240229120000 +0000\" stop=\"20240229130000 +0000\" channel=\"b\"><title>Other</title></programme>"
        "<programme start=\"20200101120000 +0000\" stop=\"20200101130000 +0000\" channel=\"a\"><title>Old</title></programme></tv>";
    long long now = 1709206200;  // 11:30
    for (size_t chunk : {size_t(1), size_t(7), xml.size()}) {
        XmltvReader reader({"a"}, now - 3600, now + 86400);
        for (size_t i = 0; i < xml.size(); i += chunk) reader.feed(std::string_view(xml).substr(i, chunk));
        EQUAL(reader.programmes.size(), 1u);
        EQUAL(reader.programmes["a"].size(), 2u);
        auto result = findNowNext(reader.programmes["a"], now);
        EQUAL(result.now.title, "TG & Meteo \xC3\xA8");
        EQUAL(result.next.title, "Film <1>");
    }

    auto listings = parseXtreamEpg(
        R"({"epg_listings":[{"title":"Q2lhbyE=","start_timestamp":"100","stop_timestamp":200},{"title":null}]})");
    EQUAL(listings.size(), 1u);
    EQUAL(listings[0].title, "Ciao!");
    EQUAL(parseXtreamEpg("[]").size(), 0u);
}

static void testProgrammeDescription() {
    // "Ciao!" and "Line one\nline two" in base64
    auto listings = parseXtreamEpg(
        R"({"epg_listings":[
            {"title":"Q2lhbyE=","description":"TGluZSBvbmUKbGluZSB0d28=","start_timestamp":1,"stop_timestamp":2},
            {"title":"Q2lhbyE=","description":null,"start_timestamp":2,"stop_timestamp":3},
            {"title":"Q2lhbyE=","start_timestamp":3,"stop_timestamp":4}]})");
    EQUAL(listings.size(), 3u);
    EQUAL(listings[0].description, "Line one line two");
    EQUAL(listings[1].description, "");
    EQUAL(listings[2].description, "");

    auto readXmltv = [](const std::string& elements) {
        XmltvReader reader({"a"}, 0, 86400 * 2);
        reader.feed("<programme start=\"19700101010000\" stop=\"19700102000000\" channel=\"a\"><title>T</title>" +
                    elements + "</programme>");
        return reader.programmes["a"].at(0);
    };
    EQUAL(readXmltv("<desc lang=\"it\">Tom &amp; Jerry</desc>").description, "Tom & Jerry");
    EQUAL(readXmltv("<desc><![CDATA[A <b>]]></desc>").description, "A <b>");
    EQUAL(readXmltv("").description, "");
    EQUAL(readXmltv("<desc/>").description, "");
    EQUAL(readXmltv("<desc/>").title, "T");

    // Every offset of the two-byte characters around the limit
    for (const std::string prefix : {"", "x"}) {
        std::string text = prefix;
        while (text.size() < MAX_DESCRIPTION_BYTES * 2) text += "\xC3\xA8";
        const auto cut = readXmltv("<desc>" + text + "</desc>").description;
        const std::string ellipsis = "\xE2\x80\xA6";
        EQUAL(cut.size() <= MAX_DESCRIPTION_BYTES + ellipsis.size(), true);
        EQUAL(cut.size() > MAX_DESCRIPTION_BYTES - 2, true);
        EQUAL(cut.substr(cut.size() - ellipsis.size()), ellipsis);
        EQUAL((cut.size() - ellipsis.size() - prefix.size()) % 2, 0u);
    }
    const std::string exact(MAX_DESCRIPTION_BYTES, 'x');
    EQUAL(readXmltv("<desc>" + exact + "</desc>").description, exact);
}

static void testProgrammeProgress() {
    const Programme programme{100, 300, "P", ""};
    EQUAL(programmeProgress(programme, 50), 0.0f);
    EQUAL(programmeProgress(programme, 100), 0.0f);
    EQUAL(programmeProgress(programme, 150), 0.25f);
    EQUAL(programmeProgress(programme, 300), 1.0f);
    EQUAL(programmeProgress(programme, 900), 1.0f);
    EQUAL(programmeProgress({}, 900), 0.0f);
}

static void testUpcomingProgrammes() {
    const std::vector<Programme> guide = {
        {300, 400, "third"}, {0, 100, "over"}, {200, 300, "second"}, {100, 200, "first"}, {400, 500, "fourth"}};

    auto programmes = upcomingProgrammes(guide, 150, 3);
    EQUAL(programmes.size(), 3u);
    EQUAL(programmes[0].title, "first");
    EQUAL(programmes[1].title, "second");
    EQUAL(programmes[2].title, "third");

    // A programme is over at the very second it stops
    EQUAL(upcomingProgrammes(guide, 200, 1)[0].title, "second");
    EQUAL(upcomingProgrammes(guide, 150, 10).size(), 4u);
    EQUAL(upcomingProgrammes(guide, 500, 3).size(), 0u);
    EQUAL(upcomingProgrammes({}, 0, 3).size(), 0u);
}

static LiveM3u8 channelOf(const std::string& group, const std::string& url) {
    LiveM3u8 channel;
    channel.groupTitle = group;
    channel.url        = url;
    return channel;
}

static void testChannelGroups() {
    const LiveM3u8ListResult channels = {channelOf("News", "n1"), channelOf("Adults", "a1"), channelOf("News", "n2"),
                                         channelOf("", "x1")};
    // Saved with an old category, and with a channel that is not in the playlist any more
    const LiveM3u8ListResult favorites = {channelOf("Old", "n2"), channelOf("News", "gone"), channelOf("Adults", "a1")};
    const auto locked                  = [](const std::string& category) { return category == "Adults"; };
    const auto unlocked                = [](const std::string&) { return false; };

    auto groups = liveGroups(channels, {"Adults", "News", ""}, favorites, locked);
    EQUAL(groups.size(), 5u);
    EQUAL(groups[0].kind == GroupKind::ALL, true);
    EQUAL(groups[0].count, 3u);
    EQUAL(groups[1].kind == GroupKind::FAVORITES, true);
    EQUAL(groups[1].count, 1u);
    EQUAL(groups[2].name, "Adults");
    EQUAL(groups[2].count, 1u);
    EQUAL(groups[3].count, 2u);
    EQUAL(groups[4].kind == GroupKind::CATEGORY, true);
    EQUAL(groups[4].count, 1u);
    EQUAL(liveGroups(channels, {"Adults", "News", ""}, favorites, unlocked)[1].count, 2u);

    auto favorite = channelsOfGroup(channels, groups[1], favorites, locked);
    EQUAL(favorite.size(), 1u);
    EQUAL(favorite[0].groupTitle, "News");
    EQUAL(channelsOfGroup(channels, groups[0], favorites, locked)[2].url, "x1");
    EQUAL(channelsOfGroup(channels, groups[3], favorites, locked)[1].url, "n2");
}

static void testLastWatched() {
    const LiveM3u8ListResult channels = {channelOf("News", "n1"), channelOf("Adults", "a1"), channelOf("News", "n2")};
    const auto hidden                 = [](const LiveM3u8& channel) { return channel.groupTitle == "Adults"; };

    // The category is the current one: the history may have an older name
    const LiveM3u8ListResult history = {channelOf("News", "gone"), channelOf("Old", "a1"), channelOf("Old", "n2"),
                                        channelOf("News", "n1")};
    const auto* last = lastWatched(history, channels, hidden);
    EQUAL(last != nullptr, true);
    if (last) EQUAL(last->url, "n2");
    EQUAL(lastWatched({}, channels, hidden) == nullptr, true);
    EQUAL(lastWatched({channelOf("News", "a1")}, channels, hidden) == nullptr, true);
}

static void testCache() {
    auto folder = std::filesystem::temp_directory_path() / "tsvitch-tests";
    std::filesystem::remove_all(folder);
    std::string path = (folder / "sub" / "channels.bin").string();
    ChannelCache cache(path);

    Playlist saved, loaded;
    long long age  = -1;
    saved.epgUrl   = "http://epg";
    saved.channels = parseM3u("#EXTINF:-1 tvg-id=\"x\" group-title=\"G\",One\nhttp://a/1.mp4\n#EXTINF:-1,Two\nhttp://a/2").channels;
    EQUAL(cache.load("src", 100, loaded, age), false);
    EQUAL(cache.save("src", saved, 100), true);
    EQUAL(cache.save("src", saved, 100), true);  // replaces an existing file
    EQUAL(cache.load("src", 160, loaded, age), true);
    EQUAL(age, 60);
    EQUAL(loaded.epgUrl, "http://epg");
    EQUAL(loaded.channels.size(), 2u);
    EQUAL(loaded.channels[0].type, int(CONTENT_MOVIE));
    EQUAL(loaded.channels[1].title, "Two");
    EQUAL(cache.load("other", 160, loaded, age), false);

    std::string data;
    EQUAL(readFile(path, data), true);
    for (size_t size = 0; size < data.size(); size++) {  // every possible truncation
        writeFileSafely(path, data.substr(0, size));
        EQUAL(cache.load("src", 160, loaded, age), false);
    }
    writeFileSafely(path, data);
    std::filesystem::rename(path, path + ".tmp");  // interrupted replacement
    EQUAL(cache.load("src", 160, loaded, age), true);
    cache.remove();
    EQUAL(cache.load("src", 160, loaded, age), false);
    std::filesystem::remove_all(folder);
}

static void testVersions() {
    EQUAL(isNewerVersion("v1.0.1", 1, 0, 0), true);
    EQUAL(isNewerVersion("1.1.0", 1, 0, 5), true);
    EQUAL(isNewerVersion("v2.0", 1, 9, 9), true);
    EQUAL(isNewerVersion("v1.0.0", 1, 0, 0), false);
    EQUAL(isNewerVersion("v0.3.2", 1, 0, 0), false);
    EQUAL(isNewerVersion("v0.9.9", 1, 0, 0), false);
    EQUAL(isNewerVersion("v1.0.0-beta", 1, 0, 0), false);
    EQUAL(isNewerVersion("nightly", 1, 0, 0), false);
    EQUAL(isNewerVersion("", 1, 0, 0), false);
}

int main() {
    testM3u();
    testXtream();
    testTrim();
    testMovieDetails();
    testIsXtreamMovie();
    testSeriesDetails();
    testRedact();
    testEpg();
    testUpcomingProgrammes();
    testProgrammeDescription();
    testProgrammeProgress();
    testChannelGroups();
    testLastWatched();
    testCache();
    testVersions();
    if (failures) {
        std::cerr << failures << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All tests passed\n";
}
