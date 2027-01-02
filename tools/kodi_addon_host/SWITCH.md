# Kodi addon host on Nintendo Switch (status & recipe)

**Status: not working yet — blocked on a capable CPython for libnx.** The
desktop feature is complete; this document is the honest state of the Switch
port and what it needs.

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

## The blocker: the available Switch CPython is too minimal

A static CPython 3.14 for Switch exists — [nx-mod/python-nx][pynx] (from the
`PyNeXt` / `kodi-ns2` lineage). Its `build.sh` cross-builds `libpython3.14.a`
into `$DEVKITPRO/portlibs/switch` with the stdlib as a `.zip` for the SD card,
with **no dynamic loading** (our shims and a Python addon are pure Python, so
that part is fine).

But as shipped that build **omits what real streaming addons need**:

- **No `_ssl`** — `PKG_CONFIG_LIBDIR=/nonexistent` and no TLS library, so HTTPS
  is impossible. RaiPlay and essentially every streaming addon fetch over HTTPS.
- **`_socket`** is not in `Setup.local`; networking is at best uncertain.
- **`pyexpat` and `_elementtree` are stubbed to return `NULL`**, so
  `xml.etree.ElementTree` does not work — and our `host.py` parses each
  `addon.xml` with it, as does RaiPlay.
- Several more modules are stubbed (`_hashlib`, `_bz2`, `_lzma`, `_decimal`…).

So even after building python-nx, `plugin.video.raitv` could not run on Switch.

## What a working Switch port requires

1. A **custom CPython-for-libnx build** that additionally compiles in, statically:
   - `pyexpat` (bundle libexpat or Python's `expat`) — needed by our engine and
     most addons;
   - `_socket` (libnx provides BSD sockets via `<sys/socket.h>` + `socketInitialize`);
   - `_ssl` against a TLS library ported to Switch (mbedTLS or OpenSSL for
     devkitPro) — the hardest part; without it, no HTTPS.
   Add these to `Modules/Setup.local` and link the libraries, instead of the
   current stubs.
2. **Runtime init** (to add in `KodiAddonHost`, under `#ifdef __SWITCH__`):
   - `socketInitializeDefault()` at startup (and `socketExit()` on shutdown);
   - point CPython at the stdlib zip on SD and at the engine dir via `PyConfig`
     (`module_search_paths`) before `Py_InitializeFromConfig`;
   - feed the system CA bundle to `ssl` (ship one on SD) for certificate checks.
3. **On-hardware validation**: memory use (applet mode is tight), startup time,
   and that HTTPS + HLS playback through libmpv actually work.

## Building python-nx (for when the modules above are added)

devkitPro is at `/opt/devkitpro`; `build.sh` expects `/etc/profile.d/devkit-env.sh`
(Linux/docker). On macOS, set `DEVKITPRO=/opt/devkitpro` and skip that `source`.
The build downloads CPython, builds a host interpreter, then cross-builds the
static target lib and installs into `$DEVKITPRO/portlibs/switch` (the final
`install`/`cp` use `sudo`). Budget time and ~2 GB of disk for two CPython builds.

## Recommendation

Until a CPython-for-libnx with `_ssl`/`_socket`/`pyexpat` exists and is tested on
hardware, ship the addon host **desktop-only**. Switch users who want Kodi's full
addon library are better served by **Switchroot + Kodi** (a real Linux/Android OS
on the console) today.

[pynx]: https://github.com/nx-mod/python-nx
