#include "core/epg_parser.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <nlohmann/json.hpp>

#include "core/playlist_parser.hpp"

namespace tsvitch {

NowNext findNowNext(const std::vector<Programme>& programmes, long long time) {
    NowNext result;
    for (const auto& programme : programmes) {
        if (programme.start <= time && time < programme.stop) {
            result.now = programme;
        } else if (programme.start > time && (result.next.title.empty() || programme.start < result.next.start)) {
            result.next = programme;
        }
    }
    return result;
}

std::vector<Programme> upcomingProgrammes(std::vector<Programme> programmes, long long time, size_t limit) {
    programmes.erase(std::remove_if(programmes.begin(), programmes.end(),
                                    [time](const Programme& programme) { return programme.stop <= time; }),
                     programmes.end());
    std::sort(programmes.begin(), programmes.end(),
              [](const Programme& a, const Programme& b) { return a.start < b.start; });
    if (programmes.size() > limit) programmes.resize(limit);
    return programmes;
}

float programmeProgress(const Programme& programme, long long time) {
    if (programme.stop <= programme.start) return 0;
    const float progress = static_cast<float>(time - programme.start) / static_cast<float>(programme.stop - programme.start);
    return std::clamp(progress, 0.0f, 1.0f);
}

std::string formatClock(long long time) {
    const std::time_t value = time;
    char text[16];
    std::strftime(text, sizeof(text), "%H:%M", std::localtime(&value));
    return text;
}

std::string formatPeriod(const Programme& programme) {
    return formatClock(programme.start) + " – " + formatClock(programme.stop);
}

long long parseXmltvTime(const std::string& text) {
    if (text.size() < 12 || !std::all_of(text.begin(), text.begin() + 12, [](unsigned char c) { return std::isdigit(c); }))
        return 0;
    auto number = [&text](size_t pos, size_t count) { return std::atoi(text.substr(pos, count).c_str()); };
    long long year = number(0, 4), month = number(4, 2), day = number(6, 2);
    long long seconds = number(8, 2) * 3600LL + number(10, 2) * 60LL;
    if (text.size() >= 14 && std::isdigit((unsigned char)text[12])) seconds += number(12, 2);

    // Days since 1970-01-01 in the proleptic Gregorian calendar
    year -= month <= 2;
    long long era       = year / 400;
    long long yearOfEra = year - era * 400;
    long long dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    long long dayOfEra  = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    long long result    = (era * 146097 + dayOfEra - 719468) * 86400 + seconds;

    size_t sign = text.find_first_of("+-", 12);
    if (sign != std::string::npos && sign + 4 < text.size()) {
        long long offset = number(sign + 1, 2) * 3600LL + number(sign + 3, 2) * 60LL;
        result += text[sign] == '+' ? -offset : offset;
    }
    return result;
}

std::string decodeBase64(const std::string& text) {
    std::string out;
    unsigned int bits = 0;
    int count         = 0;
    for (unsigned char c : text) {
        int value;
        if (c >= 'A' && c <= 'Z') value = c - 'A';
        else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
        else if (c >= '0' && c <= '9') value = c - '0' + 52;
        else if (c == '+' || c == '-') value = 62;
        else if (c == '/' || c == '_') value = 63;
        else continue;
        bits = (bits << 6) | static_cast<unsigned int>(value);
        if ((count += 6) >= 8) out += static_cast<char>((bits >> (count -= 8)) & 0xFF);
    }
    return out;
}

static std::string cleanDescription(const std::string& text) {
    std::string result = sanitizeText(text);
    if (result.size() <= MAX_DESCRIPTION_BYTES) return result;
    size_t end = MAX_DESCRIPTION_BYTES;
    // Not in the middle of a UTF-8 character
    while (end > 0 && (static_cast<unsigned char>(result[end]) & 0xC0) == 0x80) end--;
    return result.substr(0, end) + "…";
}

static long long jsonNumber(const nlohmann::json& item, const char* key) {
    if (!item.contains(key)) return 0;
    const auto& value = item[key];
    if (value.is_number()) return value.get<long long>();
    return value.is_string() ? std::atoll(value.get<std::string>().c_str()) : 0;
}

std::vector<Programme> parseXtreamEpg(const std::string& body) {
    std::vector<Programme> programmes;
    auto data = nlohmann::json::parse(body, nullptr, false);
    if (!data.is_object() || !data.contains("epg_listings") || !data["epg_listings"].is_array()) return programmes;
    for (const auto& item : data["epg_listings"]) {
        if (!item.is_object() || !item.contains("title") || !item["title"].is_string()) continue;
        Programme programme;
        programme.start = jsonNumber(item, "start_timestamp");
        programme.stop  = jsonNumber(item, "stop_timestamp");
        programme.title = sanitizeText(decodeBase64(item["title"].get<std::string>()));
        if (item.contains("description") && item["description"].is_string())
            programme.description = cleanDescription(decodeBase64(item["description"].get<std::string>()));
        if (programme.start && programme.stop > programme.start && !programme.title.empty())
            programmes.push_back(std::move(programme));
    }
    return programmes;
}

static std::string attribute(std::string_view tag, const std::string& name) {
    size_t pos = tag.find(" " + name + "=");
    if (pos == std::string_view::npos) return "";
    pos += name.size() + 2;
    if (pos >= tag.size()) return "";
    char quote = tag[pos++];
    size_t end = tag.find(quote, pos);
    return end == std::string_view::npos ? "" : std::string(tag.substr(pos, end - pos));
}

static void appendUtf8(std::string& out, unsigned long code) {
    if (code < 0x80) {
        out += static_cast<char>(code);
    } else if (code < 0x800) {
        out += static_cast<char>(0xC0 | (code >> 6));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
        out += static_cast<char>(0xE0 | (code >> 12));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else if (code < 0x110000) {
        out += static_cast<char>(0xF0 | (code >> 18));
        out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
}

static std::string unescapeXml(std::string_view text) {
    if (text.substr(0, 9) == "<![CDATA[") {
        text.remove_prefix(9);
        return std::string(text.substr(0, text.find("]]>")));
    }
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        size_t end = text[i] == '&' ? text.find(';', i) : std::string_view::npos;
        if (end == std::string_view::npos || end - i > 10) {
            out += text[i];
            continue;
        }
        std::string entity(text.substr(i + 1, end - i - 1));
        if (entity == "amp") out += '&';
        else if (entity == "lt") out += '<';
        else if (entity == "gt") out += '>';
        else if (entity == "quot") out += '"';
        else if (entity == "apos") out += '\'';
        else if (entity.size() > 1 && entity[0] == '#')
            appendUtf8(out, entity[1] == 'x' ? std::strtoul(entity.c_str() + 2, nullptr, 16)
                                             : std::strtoul(entity.c_str() + 1, nullptr, 10));
        i = end;
    }
    return out;
}

static std::string_view elementText(std::string_view parent, const std::string& name) {
    const size_t open  = parent.find("<" + name);
    const size_t begin = open == std::string_view::npos ? open : parent.find('>', open);
    const size_t end   = begin == std::string_view::npos ? begin : parent.find("</" + name + ">", begin);
    return end == std::string_view::npos ? std::string_view() : parent.substr(begin + 1, end - begin - 1);
}

void XmltvReader::readProgramme(std::string_view element) {
    std::string_view tag = element.substr(0, element.find('>'));
    std::string channel  = unescapeXml(attribute(tag, "channel"));
    if (!channels.count(channel)) return;

    Programme programme;
    programme.start = parseXmltvTime(attribute(tag, "start"));
    programme.stop  = parseXmltvTime(attribute(tag, "stop"));
    if (!programme.start || programme.stop <= from || programme.start >= to) return;

    programme.title       = sanitizeText(unescapeXml(elementText(element, "title")));
    programme.description = cleanDescription(unescapeXml(elementText(element, "desc")));
    if (!programme.title.empty()) programmes[channel].push_back(std::move(programme));
}

void XmltvReader::feed(std::string_view chunk) {
    static const std::string_view OPEN = "<programme", CLOSE = "</programme>";
    static const size_t MAX_ELEMENT = 1024 * 1024;

    buffer.append(chunk);
    std::string_view text(buffer);
    size_t position = 0;
    while (true) {
        size_t open = text.find(OPEN, position);
        if (open == std::string_view::npos) {
            // Keep only what could be the beginning of the next tag
            position = std::max(position, text.size() - std::min(text.size(), OPEN.size()));
            break;
        }
        position     = open;
        size_t close = text.find(CLOSE, open);
        if (close == std::string_view::npos) {
            if (text.size() - open > MAX_ELEMENT) position = open + OPEN.size();
            break;
        }
        readProgramme(text.substr(open, close - open));
        position = close + CLOSE.size();
    }
    buffer.erase(0, position);
}

}  // namespace tsvitch
