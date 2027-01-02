# Kodi addon host on Nintendo Switch (status & recipe)

**Status: in progress.** A capable static CPython for Switch now builds and is
installed; what remains is HTTPS (no OpenSSL on Switch), the Switch runtime
init, and on-hardware testing. The desktop feature is complete and shippable
today.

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

## The remaining blocker: HTTPS (no OpenSSL)

CPython's `_ssl` needs **OpenSSL**, and devkitPro ships none for Switch (only
`switch-mbedtls` and `switch-curl`, which `_ssl` cannot use). So `ssl` is not
built and Python-level HTTPS (`urllib`/`requests`) cannot work on Switch.

The plan that does not require porting OpenSSL: **route addon HTTP(S) through
TsVitch's C++ layer**, which already does HTTPS on Switch via curl + mbedTLS.
Expose a `host.http_request(url, method, headers, body)` from C++ to Python and
install a custom `urllib.request` handler (in the engine / a `sitecustomize`)
that uses it. This covers `urllib`-based addons; `requests`-based addons would
need a small `requests` transport adapter on top of the same bridge.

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
2. **Runtime init** in `KodiAddonHost`, under `#ifdef __SWITCH__`:
   - `socketInitializeDefault()` at startup (`socketExit()` on shutdown);
   - point CPython at `python3.14.zip` on SD and the engine dir via `PyConfig`
     (`module_search_paths`) before `Py_InitializeFromConfig`.
3. **Switch build + packaging**: build TsVitch with `-DTSVITCH_KODI_ADDONS=ON`
   linking the lib above, ship `python3.14.zip` and the engine on SD/romfs.
4. **On-hardware validation**: memory use (applet mode is tight), startup time,
   and HTTPS + HLS playback through libmpv.

Until the bridge and on-hardware testing are done, ship the addon host
**desktop-only**; Switchroot + Kodi remains the full-library option for Switch
users today.

[pynx]: https://github.com/nx-mod/python-nx
