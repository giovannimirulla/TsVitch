"""A tiny Kodi-style video plugin, written the ordinary Kodi way.

It exists only to exercise the TsVitch addon host: it builds a directory with
one folder and one playable item, and resolves the playable item to a public
test HLS stream. Nothing here is TsVitch-specific — a real addon (e.g. RaiPlay)
uses the same xbmc* calls.
"""
import sys
from urllib.parse import parse_qsl, urlencode

import xbmcgui
import xbmcplugin

_BASE = sys.argv[0]
_HANDLE = int(sys.argv[1])
_QUERY = dict(parse_qsl(sys.argv[2][1:])) if len(sys.argv) > 2 and sys.argv[2].startswith("?") else {}

# A public, DRM-free HLS test stream (Apple's reference bip-bop playlist).
_DEMO_STREAM = "https://devstreaming-cdn.apple.com/videos/streaming/examples/img_bipbop_adv_example_fmp4/master.m3u8"


def _url(**kwargs):
    return _BASE + "?" + urlencode(kwargs)


def _root():
    xbmcplugin.setPluginCategory(_HANDLE, "Demo")
    xbmcplugin.setContent(_HANDLE, "videos")

    folder = xbmcgui.ListItem(label="Live (placeholder folder)")
    folder.setArt({"icon": "DefaultFolder.png"})
    xbmcplugin.addDirectoryItem(_HANDLE, _url(mode="folder", id="live"), folder, isFolder=True)

    movie = xbmcgui.ListItem(label="Big Buck Bunny (HLS)")
    movie.setInfo("video", {"title": "Big Buck Bunny", "plot": "Demo stream.", "mediatype": "movie"})
    movie.setArt({"thumb": "https://peach.blender.org/wp-content/uploads/bbb-splash.png"})
    xbmcplugin.addDirectoryItem(_HANDLE, _url(mode="play", id="bbb"), movie, isFolder=False)

    xbmcplugin.endOfDirectory(_HANDLE)


def _play():
    item = xbmcgui.ListItem(path=_DEMO_STREAM)
    item.setMimeType("application/vnd.apple.mpegurl")
    item.setProperty("inputstream", "inputstream.adaptive")
    item.setProperty("inputstream.adaptive.manifest_type", "hls")
    xbmcplugin.setResolvedUrl(_HANDLE, True, item)


def main():
    mode = _QUERY.get("mode")
    if mode == "play":
        _play()
    else:
        _root()


if __name__ == "__main__":
    main()
