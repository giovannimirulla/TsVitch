// Standalone check that the C++ KodiAddonHost can embed CPython and run an
// addon through host.py. Not part of the app build; compiled by hand, e.g.:
//
//   g++ -std=c++17 -DTSVITCH_KODI_ADDONS \
//       -I tsvitch/include -I library/nlohmann_json/single_include \
//       $(python3-config --includes) \
//       tools/kodi_addon_host/embed_test.cpp tsvitch/source/core/kodi_addon_host.cpp \
//       $(python3-config --ldflags --embed) -o /tmp/embed_test
//
//   /tmp/embed_test <hostDir> <addonDir> <profileDir> <route> [handle]
#include <cstdio>
#include <string>

#include "core/kodi_addon_host.hpp"

using tsvitch::KodiAddonHost;
using tsvitch::KodiRunResult;

int main(int argc, char** argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: %s <hostDir> <addonDir> <profileDir> <route> [handle]\n", argv[0]);
        return 2;
    }
    const std::string hostDir = argv[1];
    const std::string addonDir = argv[2];
    const std::string profile = argv[3];
    const std::string route = argv[4];
    const int handle = (argc > 5) ? atoi(argv[5]) : 1;

    KodiAddonHost host(hostDir, addonDir, profile);
    printf("ready=%d\nroute=%s\n", host.ready() ? 1 : 0, route.c_str());

    KodiRunResult r = host.runRoute(route, handle);
    if (!r.ok) {
        printf("ok=0\nerror (first line): %s\n", r.error.substr(0, r.error.find('\n')).c_str());
        return 0;
    }
    printf("ok=1 content=%s items=%zu\n", r.content.c_str(), r.items.size());
    for (const auto& it : r.items) {
        printf("  %s  %-40s -> %s\n", it.isFolder ? "DIR " : "PLAY", it.label.c_str(), it.url.c_str());
    }
    if (r.hasResolved) {
        printf("resolved: %s  (mime=%s)\n", r.resolvedUrl.c_str(), r.resolvedMimeType.c_str());
        for (const auto& p : r.resolvedProperties) {
            printf("    prop %s = %s\n", p.first.c_str(), p.second.c_str());
        }
    }
    return 0;
}
