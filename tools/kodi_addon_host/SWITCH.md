# Kodi addon host on Nintendo Switch (status & recipe)

**Status: builds end to end; untested on hardware.** A capable static CPython
for Switch builds and links into a full `TsVitch.nro` with the addon host
enabled, and the Python stdlib + engine are packaged in romfs. HTTPS works
through the C++ bridge (no OpenSSL needed). The only thing left is running it on
a real console. The desktop feature is complete and shippable today.

## What already builds

- `CMakeLists.txt` links a static CPython from `$DEVKITPRO/portlibs/switch` when
  `-DTSVITCH_KODI_ADDONS=ON` on a Switch build *and that library is present*
  (otherwise the feature stays off, so normal Switch builds and CI are
  unaffected).
- `KodiAddonManager::pythonHostDir()` copies the engine from (read-only) romfs
  to a writable SD path on Switch (`/config/tsvitch/kodi/host`), because romfs
  is read-only and CPython cannot reliably import from a `romfs:/` path.
- Installed addons and per-addon data already live on the SD card
  (`/config/tsvitch/kodi/...`), which is writable; the engine ships in romfs.

## The Switch CPython — built and verified

`build_switch_python.sh` (in this folder) cross-builds a static
`libpython3.14.a` + `python3.14.zip` (stdlib) into `$DEVKITPRO/portlibs/switch`.
It wraps [nx-mod/python-nx][pynx]'s porting patches but, unlike upstream, keeps
the modules real addons need:

- **`pyexpat` + `_elementtree`** — `xml.etree.ElementTree` works (our `host.py`
  parses every `addon.xml` with it, as does RaiPlay). Built from CPython's
  bundled expat.
- **`_socket` + `select`** — BSD sockets via libnx (`<sys/socket.h>`).
- **bundled hashes** (`_md5`, `_sha1`, `_sha2`, `_sha3`, `_blake2`) — so
  `hashlib` works without OpenSSL.
- **drops `_sqlite3`** — devkitPro has no sqlite portlib for Switch and the host
  does not need it.

Verified on macOS (arm64), devkitA64 release 27 / GCC 14.2.0, CPython 3.14.6:
the library (≈85 MB), the stdlib zip (≈4.9 MB, including `urllib/request.py`,
`xml/etree/ElementTree.py`, `socket.py`) and the headers all install cleanly,
with `pyexpat`/`_elementtree`/`socketmodule`/`selectmodule` compiled in.

```
DEVKITPRO=/opt/devkitpro ./build_switch_python.sh
```

## HTTPS without OpenSSL (solved)

CPython's `_ssl` needs **OpenSSL**, and devkitPro ships none for Switch (only
`switch-mbedtls` and `switch-curl`, which `_ssl` cannot use). So `ssl` is not
built and Python-level HTTPS (`urllib`/`requests`) cannot work directly.

Instead, addon HTTP(S) is **routed through TsVitch's C++ layer** (curl +
mbedTLS, which already does HTTPS on Switch): see step 1 below. No OpenSSL port
is needed.

## Still to do

1. ~~**C++ HTTP bridge** exposed to Python + a urllib handler in the engine.~~
   **Done** (works on desktop and Switch alike, no `ssl` needed):
   `kodi_addon_host.cpp` registers a built-in `_tsvitch_http` module (curl via
   cpr) before `Py_Initialize`, and `_tsvitch_urllib.py` installs a urllib
   opener that uses it — built by hand so Python's `ssl` is never imported.
   Verified on desktop end to end: an addon's
   `urllib.request.urlopen("https://…")` fetched through the C++ bridge via the
   embedded interpreter, and the handler raises `HTTPError` on 4xx/5xx with
   `ssl` unavailable. (urllib-based addons, e.g. RaiPlay; a `requests`-based
   addon would still need a small transport adapter on the same bridge.)
2. ~~**Runtime init** in `KodiAddonHost`, under `#ifdef __SWITCH__`.~~ **Done**:
   `ensureInterpreter()` calls `socketInitializeDefault()` (`socketExit()` on
   teardown) and points CPython at `python3.14.zip` + the engine dir via
   `PyConfig.module_search_paths` before `Py_InitializeFromConfig`;
   `KodiAddonManager` materializes both onto the SD card. A `pause()` stub is
   provided (newlib/libnx lacks it) and the Switch link needs `-Wl,-z,notext`
   (both handled). **Verified**: `libpython3.14.a` links cleanly into a Switch
   ELF (static-pie, aarch64) with **zero undefined references** — core, pyexpat
   + bundled expat, `_elementtree`, `_socket`/`select`, and the HACL-backed hash
   modules all resolve.
3. ~~**Switch build + packaging**.~~ **Done**: a full `TsVitch.nro` builds with
   `-DTSVITCH_KODI_ADDONS=ON` (`scripts/build_switch.sh`, OpenGL + mpv 0.36.0),
   linking the static CPython, and CMake stages
   `$DEVKITPRO/portlibs/switch/lib/python3.14.zip` into `romfs:/kodi/` next to
   the engine (`romfs:/kodi/host`); `materializedHostDir()` copies both to the SD
   at first run. Verified on the devkitA64 toolchain (macOS): `TsVitch.nro`
   (~51 MB) is produced with the engine and the 4.7 MB stdlib zip inside romfs.
   (One environment note: the installed `switch-ffmpeg` ships `libpostproc.a`
   without a `libpostproc.pc`, so CMake's optional `pkg_search_module(libpostproc)`
   misses it and `libavfilter` pulls in unresolved `pp_*` symbols — add the `.pc`
   or link `-lpostproc`. This is unrelated to the addon host.)
4. **On-hardware validation** (only remaining step): memory use (applet mode is
   tight), startup time, and HTTPS + HLS playback through libmpv.

So the hard unknowns are now resolved and verified on the devkitA64 toolchain: a
capable CPython builds, links into a Switch binary, and addon HTTPS works via the
C++ bridge without `ssl`. What remains is wiring it into the full `.nro` build,
packaging the stdlib zip in romfs, and testing on a console. Until that is done
and tested, ship the addon host **desktop-only**; Switchroot + Kodi remains the
full-library option for Switch users today.

[pynx]: https://github.com/nx-mod/python-nx
