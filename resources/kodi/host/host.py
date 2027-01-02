#!/usr/bin/env python3
"""TsVitch Kodi addon host — clean-room prototype (milestone 1).

Runs a Kodi Python *plugin* addon the way Kodi does — by executing its
pluginsource script with ``sys.argv = [base_url, handle, query]`` — while the
xbmc* modules it imports are OUR reimplementations (see kodi_shims/). It then
captures what the addon produced: a directory listing, or a resolved playback
URL, and prints it as JSON.

That JSON is the contract the TsVitch C++ side will consume later: it renders
the items in a borealis list and hands a resolved URL to the libmpv player. In
the real app this same driving logic runs through an embedded CPython; here it
runs under the host interpreter so we can prove the model end to end.

No Kodi source is used or copied: only the public addon API is reimplemented
for interoperability, and the addon itself is the user's own install.

Usage:
    python3 host.py --addon <addon_dir> --route "plugin://<id>/?<query>" [--handle N]
"""
import argparse
import json
import os
import sys

# The Switch CPython build ships the _bz2 / _lzma extension modules but links no
# libbz2 / liblzma, so their C init raises SystemError. shutil (pulled in by
# urllib.request) does `import bz2` / `import lzma` guarded only by
# `except ImportError`, which the SystemError slips past -- aborting the HTTP
# bridge and any addon that touches urllib. Mark these optional compression
# modules as absent (None -> ImportError on import) so that guard fires cleanly;
# addons don't need bz2/lzma, and zlib/gzip stay available.
for _mod in ("bz2", "lzma", "zstd", "zstandard", "_bz2", "_lzma", "_zstd"):
    sys.modules.setdefault(_mod, None)


# The embedded interpreter on Switch has no console, so sys.stdout / sys.stderr
# are None. Real addons (and our xbmc.log shim) write to them and would crash
# with AttributeError; give them a writable sink that discards output.
class _NullIO:
    def write(self, *_a):
        return 0

    def flush(self):
        pass

    def isatty(self):
        return False


if sys.stderr is None:
    sys.stderr = _NullIO()
if sys.stdout is None:
    sys.stdout = _NullIO()

import xml.etree.ElementTree as ET
from urllib.parse import urlsplit

SHIM_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "kodi_shims")

# Official Kodi addon repository layout. Clean-room: we mirror only the
# documented public URL scheme at mirrors.kodi.tv to fetch an addon's declared
# dependencies the way Kodi does; no Kodi source is used or copied. Keyed by the
# repo "codename" matching the Kodi version the host emulates.
_REPO_MIRRORS = (
    "https://mirrors.kodi.tv/addons/{codename}/",
    "http://mirrors.kodi.tv/addons/{codename}/",
)
_REPO_CODENAMES = {21: "omega", 20: "nexus", 19: "matrix", 18: "leia", 17: "krypton"}
_REPO_DEFAULT_CODENAME = "nexus"


def _diag(msg):
    # Append a progress marker to <config>/kodi/last_error.log, flushed and
    # closed each time, so a hard native crash (which leaves no Python
    # traceback) can still be localized by its last surviving marker.
    try:
        base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # .../kodi
        with open(os.path.join(base, "last_error.log"), "a", encoding="utf-8") as fh:
            fh.write("py: " + str(msg) + "\n")
            fh.flush()
    except Exception:
        pass


class Host(object):
    def __init__(self, addon_dir, profile_dir):
        self.addon_dir = os.path.abspath(addon_dir)
        self.profile_dir = os.path.abspath(profile_dir)
        os.makedirs(self.profile_dir, exist_ok=True)
        self.default_addon_id, self.script, self._info = self._read_addon_xml()
        self._info["path"] = self.addon_dir
        self._info["profile"] = "special://profile/"
        self._settings = self._load_settings()
        self._strings = None  # lazily parsed strings.po map {int id: text}
        self.items = []
        self.resolved = None
        self.content = None
        self.category = None

    # ---- addon metadata ---------------------------------------------------
    def _read_addon_xml(self):
        tree = ET.parse(os.path.join(self.addon_dir, "addon.xml"))
        root = tree.getroot()
        addon_id = root.get("id", os.path.basename(self.addon_dir))
        info = {
            "id": addon_id,
            "name": root.get("name", addon_id),
            "version": root.get("version", "0.0.0"),
            "author": root.get("provider-name", ""),
        }
        script = "default.py"
        for ext in root.findall("extension"):
            if ext.get("point") == "xbmc.python.pluginsource":
                script = ext.get("library", "default.py")
        return addon_id, script, info

    # ---- dependency resolution -------------------------------------------
    # Kodi addons declare their Python dependencies in addon.xml as
    # <requires><import addon="script.module.requests"/></requires>. Those
    # modules are installed as sibling addons; their importable packages live
    # under the path the dep's own addon.xml advertises with
    # <extension point="xbmc.python.module" library="..."/>. Kodi puts every
    # such path on sys.path before running a plugin -- without that, an addon's
    # first `import requests` / `import routing` raises ImportError and the
    # whole addon fails. We reproduce that resolution (transitively), skipping
    # the virtual platform deps that are not installable Python packages.
    _BUILTIN_DEPS = frozenset({
        "xbmc.python", "xbmc.gui", "xbmc.json", "xbmc.metadata",
        "xbmc.addon", "xbmc.core", "kodi.resource", "kodi.gui",
        "inputstream.adaptive", "inputstream.rtmp", "inputstream.ffmpegdirect",
    })

    @staticmethod
    def _addon_requires(addon_dir):
        try:
            root = ET.parse(os.path.join(addon_dir, "addon.xml")).getroot()
        except Exception:
            return []
        out = []
        for req in root.findall("requires"):
            for imp in req.findall("import"):
                aid = imp.get("addon")
                if aid:
                    out.append(aid)
        return out

    @staticmethod
    def _addon_module_paths(addon_dir):
        # The import root(s) a dependency addon exposes to other addons.
        try:
            root = ET.parse(os.path.join(addon_dir, "addon.xml")).getroot()
        except Exception:
            root = None
        libs = []
        if root is not None:
            for ext in root.findall("extension"):
                if ext.get("point") == "xbmc.python.module":
                    lib = ext.get("library")
                    if lib:
                        libs.append(os.path.join(addon_dir, lib))
        if not libs:
            # Fall back to the conventional layouts when a dep omits the
            # explicit library attribute.
            for cand in ("lib", os.path.join("resources", "lib"), "libs"):
                p = os.path.join(addon_dir, cand)
                if os.path.isdir(p):
                    libs.append(p)
        return libs

    def _dependency_sys_paths(self):
        # Ordered, de-duplicated list of import roots for every (transitive)
        # installed dependency of this addon. Addons install as siblings, so
        # the addons root is this addon's parent directory.
        addons_root = os.path.dirname(self.addon_dir)
        seen = set()
        paths = []
        stack = list(self._addon_requires(self.addon_dir))
        while stack:
            dep_id = stack.pop(0)
            if dep_id in seen or self._is_builtin_dep(dep_id):
                continue
            seen.add(dep_id)
            dep_dir = os.path.join(addons_root, dep_id)
            if not os.path.isdir(dep_dir):
                _diag("dep not installed: " + dep_id)
                continue
            for p in self._addon_module_paths(dep_dir):
                if os.path.isdir(p) and p not in paths:
                    paths.append(p)
            stack.extend(self._addon_requires(dep_dir))
        return paths

    def _is_builtin_dep(self, dep_id):
        # Virtual platform deps Kodi satisfies itself; not installable modules.
        return (dep_id in self._BUILTIN_DEPS
                or dep_id.startswith("xbmc.") or dep_id.startswith("kodi."))

    # ---- repository: auto-install missing dependencies -------------------
    # Kodi keeps addons "just working" by fetching each declared dependency
    # from its repository at install time. We reproduce that: when a required
    # dependency is not present next to the addon, download it from the public
    # Kodi mirror and extract it, recursing into its own dependencies. On the
    # Switch this runs through the C++ curl bridge, so it needs no Python ssl.
    # Failures are non-fatal: the addon still runs (and may then ImportError,
    # which is no worse than before).
    def _repo_codename(self):
        major = 20
        try:
            major = int(self.info_label("System.BuildVersion").split(".")[0])
        except (TypeError, ValueError, AttributeError):
            pass
        return _REPO_CODENAMES.get(major, _REPO_DEFAULT_CODENAME)

    @staticmethod
    def _http_get(url, timeout=30, _redirects=4):
        try:
            from urllib.request import urlopen
            with urlopen(url, timeout=timeout) as resp:
                body = resp.read()
                status = getattr(resp, "status", None) or getattr(resp, "code", None) or 0
                location = ""
                try:
                    location = resp.headers.get("Location", "") or ""
                except Exception:  # noqa: BLE001
                    location = ""
            # The C++ bridge does not always follow redirects, so do it here:
            # some Kodi mirrors answer the package URL with a 3xx to a CDN.
            if status in (301, 302, 303, 307, 308) and location and _redirects > 0:
                from urllib.parse import urljoin
                nxt = urljoin(url, location)
                # mirrors.kodi.tv load-balances to geographic mirrors whose TLS
                # certs the Switch's curl does not trust (mirrors.kodi.tv itself
                # it does), so https to them fails. Follow the redirect over
                # http, which the bridge reaches everywhere.
                if nxt.startswith("https://"):
                    nxt = "http://" + nxt[len("https://"):]
                _diag("repo: GET %s -> %s redirect -> %s" % (url, status, nxt))
                return Host._http_get(nxt, timeout=timeout, _redirects=_redirects - 1)
            if status and status >= 400:
                _diag("repo: GET %s -> HTTP %s" % (url, status))
                return None
            _diag("repo: GET %s -> status=%s bytes=%d" % (url, status, len(body or b"")))
            return body or None
        except Exception as exc:  # noqa: BLE001 - network is best-effort
            _diag("repo: GET failed %s: %s" % (url, exc))
            return None

    def _repo_index(self):
        import gzip
        import time as _time
        codename = self._repo_codename()
        # Cache the (large) repo index in a shared location next to the addons
        # dir, so it is downloaded once for all addons, not once per addon.
        cache_dir = os.path.join(os.path.dirname(os.path.dirname(self.addon_dir)), "repo_cache")
        try:
            os.makedirs(cache_dir, exist_ok=True)
        except OSError:
            cache_dir = self.profile_dir
        cache = os.path.join(cache_dir, "repo_%s_addons.xml" % codename)
        data = None
        try:
            if (os.path.isfile(cache) and os.path.getsize(cache) > 0
                    and (_time.time() - os.path.getmtime(cache)) < 43200):
                with open(cache, "rb") as fh:
                    data = fh.read() or None
        except OSError:
            data = None
        from_cache = data is not None
        if data is None:
            for tmpl in _REPO_MIRRORS:
                base = tmpl.format(codename=codename)
                for name in ("addons.xml.gz", "addons.xml"):
                    raw = self._http_get(base + name, timeout=45)
                    if raw is None:
                        continue
                    if name.endswith(".gz"):
                        try:
                            raw = gzip.decompress(raw)
                        except Exception:  # noqa: BLE001 - some mirrors serve plain
                            pass
                    data = raw
                    break
                if data is not None:
                    break
        if not data:
            return None
        try:
            root = ET.fromstring(data)
        except Exception as exc:  # noqa: BLE001
            _diag("repo: index parse failed: " + repr(exc))
            return None
        if not from_cache:
            try:
                with open(cache, "wb") as fh:
                    fh.write(data)
            except OSError:
                pass
        out = {}
        for addon in root.findall("addon"):
            aid = addon.get("id")
            if aid and aid not in out:
                out[aid] = {
                    "version": addon.get("version", ""),
                    "requires": [
                        imp.get("addon")
                        for req in addon.findall("requires")
                        for imp in req.findall("import")
                        if imp.get("addon")
                    ],
                }
        return out

    def _install_from_repo(self, dep_id, version, addons_root):
        import tempfile
        codename = self._repo_codename()
        for tmpl in _REPO_MIRRORS:
            base = tmpl.format(codename=codename)
            zurl = "%s%s/%s-%s.zip" % (base, dep_id, dep_id, version)
            raw = self._http_get(zurl, timeout=90)
            if raw is None:
                continue
            tmpzip = None
            try:
                fd, tmpzip = tempfile.mkstemp(suffix=".zip", dir=addons_root)
                with os.fdopen(fd, "wb") as fh:
                    fh.write(raw)
                meta = install_addon(tmpzip, addons_root)
                _diag("repo: installed %s %s" % (dep_id, meta.get("version", "")))
                return True
            except Exception as exc:  # noqa: BLE001
                _diag("repo: install failed %s: %s" % (dep_id, repr(exc)))
                return False
            finally:
                if tmpzip:
                    try:
                        os.remove(tmpzip)
                    except OSError:
                        pass
        return False

    def _ensure_dependencies(self):
        addons_root = os.path.dirname(self.addon_dir)
        if not os.path.isdir(addons_root):
            return
        seen = set()
        stack = list(self._addon_requires(self.addon_dir))
        index = None
        while stack:
            dep_id = stack.pop(0)
            if dep_id in seen or self._is_builtin_dep(dep_id):
                continue
            seen.add(dep_id)
            dep_dir = os.path.join(addons_root, dep_id)
            if os.path.isdir(dep_dir):
                stack.extend(self._addon_requires(dep_dir))
                continue
            # Missing -> try to fetch it from the Kodi repository.
            if index is None:
                index = self._repo_index()
                if index is None:
                    _diag("repo: index unavailable; cannot auto-install deps")
                    return
            entry = index.get(dep_id)
            if entry is None:
                _diag("repo: %s not found in repository" % dep_id)
                continue
            if self._install_from_repo(dep_id, entry["version"], addons_root):
                stack.extend(entry["requires"])

    # ---- settings ---------------------------------------------------------
    def _settings_path(self):
        return os.path.join(self.profile_dir, "settings.json")

    def _load_settings(self):
        try:
            with open(self._settings_path(), encoding="utf-8") as fh:
                return json.load(fh)
        except (OSError, ValueError):
            return {}

    def _save_settings(self):
        try:
            with open(self._settings_path(), "w", encoding="utf-8") as fh:
                json.dump(self._settings, fh)
        except OSError:
            pass

    # ---- API backing (called by the xbmc* shims) -------------------------
    def log(self, msg, level=1):
        sys.stderr.write("[addon] %s\n" % msg)

    def translate_path(self, path):
        if path.startswith("special://"):
            rest = path[len("special://"):]
            head, _, tail = rest.partition("/")
            # special://home/addons/... is the real addons directory in Kodi
            # (where addons live and where a self-updating addon extracts its
            # new code), NOT userdata -- map it to the actual addons root.
            if head == "home" and (tail == "addons" or tail.startswith("addons/")):
                addons_root = os.path.dirname(self.addon_dir)
                sub = tail[len("addons"):].lstrip("/")
                return os.path.join(addons_root, sub) if sub else addons_root
            roots = {
                "home": self.profile_dir,
                "profile": self.profile_dir,
                "masterprofile": self.profile_dir,
                "temp": os.path.join(self.profile_dir, "temp"),
                "userdata": self.profile_dir,
            }
            base = roots.get(head, self.profile_dir)
            return os.path.join(base, tail) if tail else base
        return path

    def info_label(self, label):
        low = (label or "").lower()
        if low == "system.buildversion":
            # Report a modern Kodi version: addons parse this (e.g. int of the
            # major) to gate features, and an empty string makes them crash.
            return "20.0 (20.0.0) Git:tsvitch"
        return ""

    def addon_info(self, addon_id):
        return dict(self._info)

    def get_setting(self, addon_id, key):
        return self._settings.get(key, "")

    def set_setting(self, addon_id, key, value):
        self._settings[key] = str(value)
        self._save_settings()

    def localized_string(self, addon_id, string_id):
        # Kodi addons label menu entries with getLocalizedString(id); the text
        # lives in resources/language/<lang>/strings.po. Without this, every
        # localized entry renders with an empty label.
        if self._strings is None:
            self._strings = self._load_strings()
        try:
            key = int(string_id)
        except (TypeError, ValueError):
            return ""
        return self._strings.get(key, "")

    def _load_strings(self):
        lang_root = os.path.join(self.addon_dir, "resources", "language")
        if not os.path.isdir(lang_root):
            return {}
        try:
            names = os.listdir(lang_root)
        except OSError:
            return {}

        def score(n):
            low = n.lower()
            if "it_it" in low or "italian" in low:
                return 0
            if "en_gb" in low or "en_us" in low or "english" in low:
                return 1
            return 2

        for name in sorted(names, key=score):
            po = os.path.join(lang_root, name, "strings.po")
            if os.path.isfile(po):
                try:
                    return self._parse_po(po)
                except Exception as exc:
                    _diag("strings.po parse failed: " + repr(exc))
                    return {}
        return {}

    @staticmethod
    def _parse_po(path):
        def unquote(s):
            a = s.find('"')
            b = s.rfind('"')
            if a == -1 or b <= a:
                return ""
            return s[a + 1:b].replace('\\"', '"').replace("\\n", "\n").replace("\\\\", "\\")

        out = {}
        ctx = None
        field = None
        vals = {"msgid": "", "msgstr": ""}

        def store():
            if ctx is not None:
                text = vals["msgstr"] or vals["msgid"]
                if text:
                    out[ctx] = text

        with open(path, encoding="utf-8", errors="replace") as fh:
            for raw in fh:
                line = raw.strip()
                if not line or line.startswith("#"):
                    continue
                if line.startswith("msgctxt"):
                    store()
                    ctx, field = None, None
                    vals = {"msgid": "", "msgstr": ""}
                    tag = unquote(line)
                    if tag.startswith("#"):
                        try:
                            ctx = int(tag[1:])
                        except ValueError:
                            ctx = None
                elif line.startswith("msgid"):
                    field = "msgid"
                    vals["msgid"] = unquote(line)
                elif line.startswith("msgstr"):
                    field = "msgstr"
                    vals["msgstr"] = unquote(line)
                elif line.startswith('"') and field:
                    vals[field] += unquote(line)
            store()
        return out

    def add_directory_item(self, handle, url, listitem, is_folder):
        self.items.append(self._listitem_to_dict(url, listitem, is_folder))

    def end_of_directory(self, handle, succeeded):
        pass

    def set_resolved_url(self, handle, succeeded, listitem):
        self.resolved = self._listitem_to_dict(
            getattr(listitem, "path", ""), listitem, False
        )
        self.resolved["succeeded"] = bool(succeeded)

    def set_content(self, handle, content):
        self.content = content

    def set_category(self, handle, category):
        self.category = category

    def keyboard_input(self, keyboard):
        # No interactive input in the prototype; the real app shows a keyboard.
        return False

    def play(self, item, listitem):
        url = item if isinstance(item, str) and item else getattr(listitem, "path", "")
        self.resolved = {"url": url, "is_folder": False, "via": "Player.play"}

    # ---- helpers ----------------------------------------------------------
    @staticmethod
    def _split_kodi_headers(url):
        # Kodi encodes per-request HTTP headers inline as
        # "url|Header=value&Header2=value2". mpv does not understand that
        # suffix and would treat it as part of the URL, so split it off and
        # return (clean_url, {headers}). Only the text before the first '|' is
        # the real URL.
        if not url or "|" not in url:
            return url, {}
        base, _, tail = url.partition("|")
        headers = {}
        for pair in tail.split("&"):
            if "=" in pair:
                k, _, v = pair.partition("=")
                headers[k.strip()] = v
        return base, headers

    def _listitem_to_dict(self, url, listitem, is_folder):
        clean_url, headers = self._split_kodi_headers(url)
        if listitem is None:
            return {"url": clean_url, "is_folder": bool(is_folder), "headers": headers}
        path = getattr(listitem, "path", "")
        clean_path, path_headers = self._split_kodi_headers(path)
        if path_headers and not headers:
            headers = path_headers
        return {
            "url": clean_url,
            "label": getattr(listitem, "label", ""),
            "is_folder": bool(is_folder),
            "art": dict(getattr(listitem, "art", {})),
            "info": dict(getattr(listitem, "info", {})),
            "properties": dict(getattr(listitem, "properties", {})),
            "headers": headers,
            "mimetype": getattr(listitem, "mimetype", None),
            "path": clean_path,
        }

    # ---- run an addon route ----------------------------------------------
    def run(self, route, handle):
        split = urlsplit(route)
        base_url = "%s://%s/" % (split.scheme or "plugin", split.netloc or self.default_addon_id)
        query = ("?" + split.query) if split.query else ""
        sys.argv = [base_url, str(handle), query, ""]

        # When embedded in TsVitch, route urllib HTTP(S) through the C++ curl
        # bridge so addons work without Python's ssl module (absent on Switch).
        try:
            import _tsvitch_urllib

            _tsvitch_urllib.install()
            _diag("run: urllib bridge installed")
        except Exception as exc:
            _diag("run: urllib bridge skipped: " + repr(exc))

        # Fetch any declared dependency that is not installed yet, the way Kodi
        # resolves dependencies from its repository, so the addon's imports
        # succeed. Best-effort: never let it abort the run.
        try:
            self._ensure_dependencies()
        except Exception as exc:  # noqa: BLE001
            _diag("dep auto-install error: " + repr(exc))

        saved_path = list(sys.path)
        saved_modules = set(sys.modules)
        sys.path.insert(0, SHIM_DIR)
        # Dependency import roots go below the addon's own code (so the addon
        # wins a name clash) but above the shims.
        dep_paths = self._dependency_sys_paths()
        if dep_paths:
            _diag("dep paths: " + ", ".join(os.path.basename(os.path.dirname(p)) for p in dep_paths))
        for dep_path in reversed(dep_paths):
            sys.path.insert(0, dep_path)
        sys.path.insert(0, self.addon_dir)
        resources_lib = os.path.join(self.addon_dir, "resources", "lib")
        if os.path.isdir(resources_lib):
            sys.path.insert(0, resources_lib)
        try:
            # exec (not runpy.run_path) so sys.argv[0] stays the plugin:// base
            # URL that Kodi addons expect, instead of the script's file path.
            script_path = os.path.join(self.addon_dir, self.script)
            _diag("run: compiling " + self.script)
            with open(script_path, encoding="utf-8") as fh:
                code = compile(fh.read(), script_path, "exec")
            _diag("run: exec start")
            exec(code, {"__name__": "__main__", "__file__": script_path})
            _diag("run: exec done items=" + str(len(self.items)))
        except BaseException:
            import traceback
            _diag("run: exec RAISED\n" + traceback.format_exc())
            raise
        finally:
            sys.path[:] = saved_path
            for name in list(sys.modules):
                if name not in saved_modules:
                    del sys.modules[name]

        return {
            "route": route,
            "handle": handle,
            "content": self.content,
            "category": self.category,
            "resolved": self.resolved,
            "items": self.items,
        }


def _default_profile(addon_dir):
    return os.path.join(
        os.path.dirname(os.path.abspath(__file__)), ".profiles", os.path.basename(addon_dir.rstrip("/"))
    )


def run_addon(addon_dir, route, handle=1, profile=None):
    """Run one addon route and return the result dict.

    This is the entry point the TsVitch C++ side calls through an embedded
    CPython: it imports this module and invokes run_addon / run_addon_json.
    """
    _diag("run_addon: start route=" + str(route))
    if profile is None:
        profile = _default_profile(addon_dir)
    sys.path.insert(0, SHIM_DIR)
    import _kodihost  # importable now that SHIM_DIR is on sys.path
    _diag("run_addon: _kodihost imported")

    host = Host(addon_dir, profile)
    _diag("run_addon: Host built id=" + str(host.default_addon_id))
    _kodihost.HOST = host
    try:
        out = host.run(route, int(handle))
        _diag("run_addon: host.run returned items=" + str(len(out.get("items", []))))
        return out
    finally:
        _kodihost.HOST = None


def run_addon_json(addon_dir, route, handle=1, profile=None):
    """Same as run_addon but returns a JSON string (what C++ parses)."""
    return json.dumps(run_addon(addon_dir, route, handle, profile), ensure_ascii=False)


# --- install / inventory (used by the C++ KodiAddonManager) ----------------

def _provides(root):
    for ext in root.findall("extension"):
        if ext.get("point") == "xbmc.python.pluginsource":
            node = ext.find("provides")
            return (node.text or "").strip() if node is not None else ""
    return ""


def read_addon_meta(addon_dir):
    root = ET.parse(os.path.join(addon_dir, "addon.xml")).getroot()
    addon_id = root.get("id", os.path.basename(addon_dir.rstrip("/")))
    return {
        "id": addon_id,
        "name": root.get("name", addon_id),
        "version": root.get("version", ""),
        "path": os.path.abspath(addon_dir),
        "provides": _provides(root),
    }


def list_addons(dest_root):
    out = []
    if os.path.isdir(dest_root):
        for name in sorted(os.listdir(dest_root)):
            d = os.path.join(dest_root, name)
            if os.path.isfile(os.path.join(d, "addon.xml")):
                try:
                    out.append(read_addon_meta(d))
                except Exception:  # noqa: BLE001 - skip a broken addon, keep the rest
                    pass
    return out


def list_addons_json(dest_root):
    return json.dumps(list_addons(dest_root), ensure_ascii=False)


def install_addon(zip_path, dest_root):
    """Install a Kodi addon .zip into dest_root/<addon id>. Returns its meta.

    Rejects unsafe archive entries (absolute paths or ``..`` traversal).
    """
    import shutil
    import tempfile
    import zipfile

    os.makedirs(dest_root, exist_ok=True)
    with zipfile.ZipFile(zip_path) as zf:
        for name in zf.namelist():
            norm = os.path.normpath(name)
            if os.path.isabs(norm) or norm == ".." or norm.startswith(".." + os.sep):
                raise ValueError("unsafe path in zip: %s" % name)
        tmp = tempfile.mkdtemp(dir=dest_root)
        try:
            zf.extractall(tmp)
            addon_src = None
            if os.path.isfile(os.path.join(tmp, "addon.xml")):
                addon_src = tmp
            else:
                for entry in sorted(os.listdir(tmp)):
                    cand = os.path.join(tmp, entry)
                    if os.path.isdir(cand) and os.path.isfile(os.path.join(cand, "addon.xml")):
                        addon_src = cand
                        break
            if addon_src is None:
                raise ValueError("no addon.xml found in zip")
            meta = read_addon_meta(addon_src)
            final = os.path.join(dest_root, meta["id"])
            if os.path.isdir(final):
                shutil.rmtree(final)
            shutil.move(addon_src, final)
            meta["path"] = os.path.abspath(final)
            return meta
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


def install_addon_json(zip_path, dest_root):
    try:
        return json.dumps(install_addon(zip_path, dest_root), ensure_ascii=False)
    except Exception as exc:  # noqa: BLE001 - report the failure to C++ as JSON
        return json.dumps({"error": str(exc)}, ensure_ascii=False)


def main(argv=None):
    parser = argparse.ArgumentParser(description="TsVitch Kodi addon host (prototype)")
    parser.add_argument("--addon", required=True, help="path to the addon directory")
    parser.add_argument("--route", required=True, help='e.g. "plugin://id/?mode=play"')
    parser.add_argument("--handle", type=int, default=1)
    parser.add_argument("--profile", default=None, help="addon profile/data dir")
    args = parser.parse_args(argv)

    result = run_addon(args.addon, args.route, args.handle, args.profile)
    json.dump(result, sys.stdout, indent=2, ensure_ascii=False)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
