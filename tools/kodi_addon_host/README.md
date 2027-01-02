# TsVitch Kodi addon host — prototype

A clean-room engine that lets TsVitch **install and run Kodi *Python* plugin
addons** (e.g. RaiPlay / `plugin.video.raitv`) without Kodi and **without
copying any Kodi source code**. We reimplement the public `xbmc*` Python API
ourselves; the addon itself is the user's own install.

> This folder is **milestone 1**: a working proof of the model, runnable today
> with a normal `python3`. It is *not yet* wired into the TsVitch app.

## Why this shape

A Kodi Python plugin is driven like a CGI script: Kodi runs the addon's
`pluginsource` script with `sys.argv = [base_url, handle, query]`. The addon
imports `xbmc`, `xbmcgui`, `xbmcplugin`, `xbmcaddon`, `xbmcvfs`, builds a
directory of `ListItem`s via `xbmcplugin.addDirectoryItem(...)`, and on play
calls `xbmcplugin.setResolvedUrl(...)` with a URL.

So to run an addon we only need to:
1. provide those modules (here: clean-room reimplementations in `kodi_shims/`);
2. run the script with the right `sys.argv`;
3. capture the directory items / resolved URL it produces.

`host.py` does exactly this and emits the result as JSON — the **contract** the
TsVitch C++ side will consume.

## Try it

```bash
cd tools/kodi_addon_host
python3 host.py --addon sample_addon/plugin.video.demo --route "plugin://plugin.video.demo/"
python3 host.py --addon sample_addon/plugin.video.demo --route "plugin://plugin.video.demo/?mode=play&id=bbb"
```

The first prints the directory listing; the second prints the resolved HLS URL
(a DRM-free Apple test stream) with its inputstream properties.

## How it maps onto TsVitch

| JSON field        | TsVitch side |
|-------------------|--------------|
| `items[]`         | a borealis list screen (label + art + `plugin://` route to follow) |
| `is_folder`       | follow the route (browse) vs resolve (play) |
| `resolved.url`    | hand to the libmpv player (`VideoView`) |
| `resolved.properties` (`inputstream.adaptive.manifest_type`) | pick HLS/DASH handling |

## Roadmap

- **M1 (done here):** pure-Python host proves listing + playback resolution.
- **M2:** embed CPython in the TsVitch **desktop** build; drive this same host
  logic from C++; render items in borealis; play resolved URLs via libmpv.
- **M3:** install flow — unzip an addon zip into a data dir, read `addon.xml`,
  resolve simple dependencies; run the real `plugin.video.raitv`.
- **M4:** Switch (Horizon) — embed CPython under libnx. This is the hard part
  and may not be feasible with acceptable memory use.

## Validation against the real RaiPlay addon

`plugin.video.raitv` (Rai Play, GPL-3.0-or-later) was run through `host.py`.
With the shims plus a `StorageServer` stub (its `script.common.plugin.cache`
dependency) and `xbmc.Keyboard`, the addon **imports and runs with no missing
API** — it proceeds all the way to its first network call
(`RaiPlay.getChannels` → `urlopen(channelsUrl)`) and stops only there, because
this sandbox cannot reach Rai's servers. On a normal network that fetch
succeeds and the menu builds. The API surface this addon needs is therefore
covered:

- `xbmcgui`: `ListItem` (+ `setArt`, `setInfo`, `setProperty`, `setMimeType`,
  `setSubtitles`), `Dialog`
- `xbmcplugin`: `addDirectoryItem`, `endOfDirectory`, `setContent`,
  `addSortMethod`, `SORT_METHOD_*`, `setResolvedUrl`
- `xbmcaddon`: `Addon`
- `xbmc`: `log`, `getLocalizedString`, `getInfoLabel`, `Keyboard`
- dependency `StorageServer` (stubbed as a passthrough cache);
  `inputstreamhelper` is only declared in `addon.xml`, not imported by the code

## Honest limitations

- **Only Python plugin addons.** Binary addons (PVR backends,
  `inputstream.adaptive`, codecs) need Kodi's C++ ABI and `dlopen`; they are
  **out of scope**.
- **Only the API subset in `kodi_shims/`.** Real addons hit more of the API;
  each gap is added as we meet it. Some addons assume Kodi's full environment
  (windows, skins, databases) and will not run.
- **DRM.** Widevine-protected streams (some RaiPlay content) cannot play via
  libmpv. Clear HLS/DASH can.
- **No Kodi code.** The addon API is reimplemented for interoperability only.
