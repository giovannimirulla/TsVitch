#pragma once

#include <cstdio>
#include <string>
#include <tuple>

namespace tsvitch {

// Compares a release tag such as "v1.2.3" with the given version. Unknown tags are never newer.
inline bool isNewerVersion(const std::string& tag, int major, int minor, int revision) {
    int latest[3]     = {0, 0, 0};
    const char* start = tag.c_str();
    if (*start == 'v' || *start == 'V') start++;
    if (std::sscanf(start, "%d.%d.%d", &latest[0], &latest[1], &latest[2]) < 2) return false;
    return std::make_tuple(latest[0], latest[1], latest[2]) > std::make_tuple(major, minor, revision);
}

}  // namespace tsvitch
