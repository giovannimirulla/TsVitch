#include "core/channel_cache.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>

#include "utils/file_helper.hpp"

namespace tsvitch {

static const char MAGIC[] = {'T', 'S', 'V', '1'};

namespace {

class Writer {
public:
    std::string data{MAGIC, sizeof(MAGIC)};
    void number(uint64_t value) { data.append(reinterpret_cast<const char*>(&value), sizeof(value)); }
    void string(const std::string& value) {
        uint32_t size = static_cast<uint32_t>(value.size());
        data.append(reinterpret_cast<const char*>(&size), sizeof(size));
        data.append(value);
    }
};

class Reader {
public:
    explicit Reader(const std::string& data) : data(data) {
        ok = data.size() >= sizeof(MAGIC) && std::memcmp(data.data(), MAGIC, sizeof(MAGIC)) == 0;
    }
    uint64_t number() {
        uint64_t value = 0;
        read(&value, sizeof(value));
        return value;
    }
    std::string string() {
        uint32_t size = 0;
        read(&size, sizeof(size));
        if (!ok || size > data.size() - position) {
            ok = false;
            return "";
        }
        position += size;
        return data.substr(position - size, size);
    }
    bool atEnd() const { return ok && position == data.size(); }
    bool ok;

private:
    void read(void* target, size_t size) {
        if (!ok || size > data.size() - position) {
            ok = false;
            return;
        }
        std::memcpy(target, data.data() + position, size);
        position += size;
    }
    const std::string& data;
    size_t position = sizeof(MAGIC);
};

}  // namespace

// The source holds the account, which must not end up in the cache in clear text
static uint64_t fingerprint(const std::string& source) {
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : source) hash = (hash ^ c) * 1099511628211ULL;
    return hash;
}

bool ChannelCache::save(const std::string& source, const Playlist& playlist, long long now) const {
    Writer out;
    out.number(fingerprint(source));
    out.number(static_cast<uint64_t>(now));
    out.string(playlist.epgUrl);
    out.number(playlist.channels.size());
    for (const auto& channel : playlist.channels) {
        for (const std::string* field : {&channel.id, &channel.chno, &channel.title, &channel.logo, &channel.groupTitle,
                                         &channel.url})
            out.string(*field);
        out.number(static_cast<uint64_t>(channel.type));
    }
    return writeFileSafely(path, out.data);
}

bool ChannelCache::load(const std::string& source, long long now, Playlist& playlist, long long& age) const {
    std::string data;
    if (!readFile(path, data)) return false;
    Reader in(data);
    if (in.number() != fingerprint(source) || !in.ok) return false;
    age = now - static_cast<long long>(in.number());

    Playlist result;
    result.epgUrl  = in.string();
    uint64_t count = in.number();
    if (!in.ok || count > data.size()) return false;
    result.channels.reserve(count);
    for (uint64_t i = 0; i < count && in.ok; i++) {
        LiveM3u8 channel;
        for (std::string* field :
             {&channel.id, &channel.chno, &channel.title, &channel.logo, &channel.groupTitle, &channel.url})
            *field = in.string();
        channel.type = static_cast<int>(in.number());
        result.channels.push_back(std::move(channel));
    }
    if (!in.atEnd() || result.channels.empty()) return false;
    playlist = std::move(result);
    return true;
}

void ChannelCache::remove() const {
    std::remove(path.c_str());
    std::remove((path + ".tmp").c_str());
}

}  // namespace tsvitch
