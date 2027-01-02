"""Route urllib HTTP(S) through TsVitch's C++ curl bridge (``_tsvitch_http``).

host.py calls :func:`install` when the engine runs embedded in TsVitch. It lets
addons use ``urllib.request`` without Python's ``ssl`` module, which the Switch
CPython build lacks (devkitPro ships no OpenSSL). On desktop it works too; the
C++ side does the TLS. A no-op when ``_tsvitch_http`` is not available (e.g. the
plain ``python3 host.py`` CLI), so normal urllib is left untouched there.
"""

import email.message
import io
import urllib.parse
import urllib.request
import urllib.response

_DEFAULT_TIMEOUT_MS = 30000


def _open(req):
    method = req.get_method()
    headers = {}
    headers.update(getattr(req, "unredirected_hdrs", {}) or {})
    headers.update(req.headers or {})

    data = req.data
    if data is None:
        data = b""
    elif isinstance(data, str):
        data = data.encode("utf-8")
    else:
        data = bytes(data)

    import _tsvitch_http

    status, reason, hdrs, body, final_url = _tsvitch_http.request(
        req.full_url,
        method,
        {str(k): str(v) for k, v in headers.items()},
        data,
        _DEFAULT_TIMEOUT_MS,
    )

    msg = email.message.Message()
    for key, value in hdrs:
        msg[key] = value
    resp = urllib.response.addinfourl(io.BytesIO(body), msg, final_url, status)
    resp.msg = reason or ""
    return resp


def _open_following(req, _redirects=8):
    """Like :func:`_open`, but follow 3xx redirects, which the C++ curl bridge
    does not. When an https hop fails at the transport level (the Switch trusts
    only a few CA roots, so some mirrors' certs are rejected), retry that hop
    once over http. Keeps urlopen/urlretrieve working against hosts that
    redirect to a CDN or a geographic mirror (GitHub, the Kodi repo, ...)."""
    try:
        resp = _open(req)
    except OSError:
        full = req.full_url
        if full.startswith("https://"):
            alt = urllib.request.Request("http://" + full[len("https://"):],
                                         headers=dict(req.header_items()))
            return _open_following(alt, _redirects)
        raise
    try:
        status = int(getattr(resp, "status", None) or resp.getcode() or 0)
    except Exception:
        status = 0
    if status in (301, 302, 303, 307, 308) and _redirects > 0:
        location = resp.headers.get("Location") if resp.headers else None
        if location:
            nxt = urllib.parse.urljoin(req.full_url, location)
            try:
                resp.close()
            except Exception:
                pass
            newreq = urllib.request.Request(nxt)
            ua = req.get_header("User-agent")
            if ua:
                newreq.add_header("User-Agent", ua)
            return _open_following(newreq, _redirects - 1)
    return resp


class _TsvitchHandler(urllib.request.BaseHandler):
    # Run before urllib's own HTTP/HTTPS handlers (handler_order 500).
    handler_order = 100

    def http_open(self, req):
        return _open(req)

    def https_open(self, req):
        return _open(req)


def install():
    """Install a global opener backed by the C++ bridge. Returns True if active.

    Builds the OpenerDirector by hand, deliberately without urllib's HTTP/HTTPS
    handlers, so the ``ssl`` module is never imported (it does not exist on
    Switch). No-op and returns False if the bridge module is unavailable.
    """
    try:
        import _tsvitch_http  # noqa: F401
    except ImportError:
        return False

    u = urllib.request
    opener = u.OpenerDirector()
    opener.add_handler(_TsvitchHandler())
    opener.add_handler(u.HTTPDefaultErrorHandler())
    opener.add_handler(u.HTTPErrorProcessor())
    opener.add_handler(u.UnknownHandler())
    u.install_opener(opener)

    # Many real addons build and install their OWN opener (e.g. to set a
    # User-Agent), which would replace ours and then fail on https because the
    # Switch CPython has no ssl module. Route every urllib.request.urlopen
    # through the C++ bridge directly, and make install_opener a no-op, so the
    # addon can manage "its" opener without ever touching ssl.
    orig_urlopen = u.urlopen

    def _bridge_urlopen(url, data=None, timeout=None, *args, **kwargs):
        req = url if isinstance(url, u.Request) else u.Request(url, data)
        if isinstance(url, u.Request) and data is not None:
            req.data = data
        scheme = (req.type or urllib.parse.urlsplit(req.full_url).scheme or "").lower()
        if scheme in ("http", "https"):
            if not req.has_header("User-agent"):
                req.add_header("User-Agent", "Mozilla/5.0 (TsVitch)")
            return _open_following(req)
        return orig_urlopen(url, data, timeout, *args, **kwargs)

    u.urlopen = _bridge_urlopen
    u.install_opener = lambda opener=None: None
    return True
